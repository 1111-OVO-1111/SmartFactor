# ============================================================
# rag_manager.py
#
# 真实项目知识库 RAG
#
# Pipeline:
#
# 项目文件
#    ↓
# load_documents()
#    ↓
# chunk_documents()
#    ↓
# build_index()
#    ↓
# retrieve()
#    ↓
# rerank()
#    ↓
# generate()
# ============================================================

from pathlib import Path

import hashlib
import json

import numpy as np

from sentence_transformers import (
    SentenceTransformer,
    CrossEncoder
)


class RAGManager:

    # ========================================================
    # 初始化
    # ========================================================

    def __init__(
        self,
        llm,
        knowledge_base_path="knowledge_base",
        index_path="rag_index"
    ):

        self.llm = llm

        self.knowledge_base_path = Path(
            knowledge_base_path
        )

        # ====================================================
        # 持久化RAG Index目录
        # ====================================================

        self.index_path = Path(
            index_path
        )

        self.chunks_file = (
            self.index_path
            / "chunks.json"
        )

        self.embeddings_file = (
            self.index_path
            / "embeddings.npy"
        )

        self.metadata_file = (
            self.index_path
            / "metadata.json"
        )


        # ====================================================
        # Embedding模型
        # ====================================================

        print(
            "\n[RAG] 正在加载Embedding模型..."
        )

        self.embedding_model = (
            SentenceTransformer(
                "sentence-transformers/"
                "paraphrase-multilingual-MiniLM-L12-v2"
            )
        )


        # ====================================================
        # Reranker模型
        # ====================================================

        print(
            "[RAG] 正在加载Reranker模型..."
        )

        self.reranker = CrossEncoder(
            "cross-encoder/"
            "ms-marco-MiniLM-L-6-v2"
        )


        # ====================================================
        # 支持的知识库文件
        # ====================================================

        self.supported_extensions = {
            ".c",
            ".cpp",
            ".h",
            ".hpp",
            ".py",
            ".txt",
            ".md"
        }


        # ====================================================
        # 保存原始Documents
        # ====================================================

        self.documents = []


        # ====================================================
        # 保存Chunks
        # ====================================================

        self.chunks = []


        # ====================================================
        # Chunk向量
        # ====================================================

        self.chunk_embeddings = None


        # ====================================================
        # 先检查磁盘有没有有效Index
        # ====================================================

        self.initialize_index()

    # ========================================================
    # 计算知识库指纹
    #
    # 作用：
    # 判断knowledge_base里面的文件有没有发生变化。
    #
    # 文件路径 + 文件内容
    #        ↓
    # SHA256
    #        ↓
    # 一个固定字符串
    # ========================================================

    def calculate_knowledge_base_hash(
        self
    ):

        hasher = hashlib.sha256()


        if not self.knowledge_base_path.exists():

            return hasher.hexdigest()


        # ----------------------------------------------------
        # sorted非常重要
        #
        # 保证每次扫描文件顺序一致。
        # ----------------------------------------------------

        file_paths = sorted(
            self.knowledge_base_path.rglob("*")
        )


        for file_path in file_paths:

            if not file_path.is_file():
                continue


            if (
                file_path.suffix.lower()
                not in self.supported_extensions
            ):
                continue


            try:

                # --------------------------------------------
                # 文件相对路径也参与Hash
                # --------------------------------------------

                relative_path = (
                    file_path.relative_to(
                        self.knowledge_base_path
                    )
                )


                hasher.update(
                    str(relative_path)
                    .encode("utf-8")
                )


                # --------------------------------------------
                # 文件内容参与Hash
                # --------------------------------------------

                file_bytes = (
                    file_path.read_bytes()
                )


                hasher.update(
                    file_bytes
                )


            except Exception as e:

                print(
                    "[RAG] Hash计算失败:",
                    file_path,
                    e
                )


        return hasher.hexdigest()


    # ========================================================
    # 1. 读取真实项目文件
    # ========================================================

    def load_documents(self):

        print(
            "\n========== RAG Load Documents =========="
        )


        # ----------------------------------------------------
        # 知识库目录不存在
        # ----------------------------------------------------

        if not self.knowledge_base_path.exists():

            print(
                "[RAG] 知识库目录不存在：",
                self.knowledge_base_path
            )

            return []


        documents = []


        # ----------------------------------------------------
        # 递归扫描目录
        #
        # rglob("*")
        #
        # 不只是读取当前目录，
        # 子目录也会继续扫描。
        # ----------------------------------------------------

        for file_path in (
            self.knowledge_base_path.rglob("*")
        ):

            # 不是普通文件
            if not file_path.is_file():
                continue


            # 不支持的扩展名
            if (
                file_path.suffix.lower()
                not in self.supported_extensions
            ):
                continue


            # ------------------------------------------------
            # 尝试读取文件
            # ------------------------------------------------

            try:

                content = file_path.read_text(
                    encoding="utf-8"
                )


            except UnicodeDecodeError:

                # 一些Linux/C工程文件可能不是UTF-8
                # 再尝试GBK

                try:

                    content = file_path.read_text(
                        encoding="gbk"
                    )

                except Exception as e:

                    print(
                        "[RAG] 文件读取失败：",
                        file_path,
                        e
                    )

                    continue


            except Exception as e:

                print(
                    "[RAG] 文件读取失败：",
                    file_path,
                    e
                )

                continue


            # 空文件不进入知识库
            if not content.strip():
                continue


            # ------------------------------------------------
            # 一个Document
            #
            # 不只保存content，
            # 还保存source。
            #
            # 以后回答问题时可以知道：
            # 这段知识来自哪个文件。
            # ------------------------------------------------

            document = {

                "source":
                    str(file_path),

                "content":
                    content
            }


            documents.append(
                document
            )


            print(
                "[RAG] 已加载：",
                file_path
            )


        print(
            f"[RAG] 共加载 "
            f"{len(documents)} 个文件"
        )

        print(
            "========================================"
        )


        return documents


    # ========================================================
    # 2. 文档切块 Chunk
    # ========================================================

    def chunk_documents(
        self,
        documents,
        chunk_size=1000,
        overlap=200
    ):

        print(
            "\n========== RAG Chunk Documents =========="
        )


        chunks = []


        for document in documents:

            content = document[
                "content"
            ]

            source = document[
                "source"
            ]


            # ------------------------------------------------
            # start：
            # 当前Chunk从哪里开始
            # ------------------------------------------------

            start = 0

            chunk_id = 0


            while start < len(content):

                end = min(
                    start + chunk_size,
                    len(content)
                )


                chunk_text = content[
                    start:end
                ]


                # ------------------------------------------------
                # 不保存空Chunk
                # ------------------------------------------------

                if chunk_text.strip():

                    chunks.append(
                        {
                            "source":
                                source,

                            "chunk_id":
                                chunk_id,

                            "text":
                                chunk_text
                        }
                    )


                # 已经到文件末尾
                if end >= len(content):
                    break


                # ------------------------------------------------
                # overlap
                #
                # 下一块向前重复200字符
                #
                # Chunk 1:
                # 0 -------- 1000
                #
                # Chunk 2:
                #        800 -------- 1800
                #
                # 防止函数/语义正好被切断。
                # ------------------------------------------------

                start = end - overlap

                chunk_id += 1


        print(
            f"[RAG] 共生成 "
            f"{len(chunks)} 个Chunks"
        )

        print(
            "========================================="
        )


        return chunks


    # ========================================================
    # 3. 建立Embedding Index
    # ========================================================

    def build_index(self):

        print(
            "\n========== RAG Build Index =========="
        )


        if not self.chunks:

            print(
                "[RAG] 没有Chunk，无法建立索引"
            )

            self.chunk_embeddings = None

            return


        chunk_texts = [

            chunk["text"]

            for chunk in self.chunks
        ]


        print(
            "[RAG] 正在生成Chunk Embeddings..."
        )


        self.chunk_embeddings = (
            self.embedding_model.encode(
                chunk_texts,
                normalize_embeddings=True,
                show_progress_bar=True
            )
        )


        print(
            "[RAG] Embedding数量：",
            len(self.chunk_embeddings)
        )

        print(
            "===================================="
        )


    # ========================================================
    # 保存RAG Index
    # ========================================================

    def save_index(
        self,
        knowledge_hash
    ):

        print(
            "\n========== RAG Save Index =========="
        )


        # ----------------------------------------------------
        # 创建rag_index目录
        #
        # exist_ok=True：
        # 已经存在也不会报错。
        # ----------------------------------------------------

        self.index_path.mkdir(
            parents=True,
            exist_ok=True
        )


        # ----------------------------------------------------
        # 1. 保存Chunks
        # ----------------------------------------------------

        with open(
            self.chunks_file,
            "w",
            encoding="utf-8"
        ) as f:

            json.dump(
                self.chunks,
                f,
                ensure_ascii=False,
                indent=2
            )


        # ----------------------------------------------------
        # 2. 保存Embeddings
        # ----------------------------------------------------

        np.save(
            self.embeddings_file,
            self.chunk_embeddings
        )


        # ----------------------------------------------------
        # 3. 保存Metadata
        # ----------------------------------------------------

        metadata = {

            "knowledge_hash":
                knowledge_hash,

            "document_count":
                len(self.documents),

            "chunk_count":
                len(self.chunks)
        }


        with open(
            self.metadata_file,
            "w",
            encoding="utf-8"
        ) as f:

            json.dump(
                metadata,
                f,
                ensure_ascii=False,
                indent=2
            )


        print(
            "[RAG] Chunks已保存：",
            self.chunks_file
        )

        print(
            "[RAG] Embeddings已保存：",
            self.embeddings_file
        )

        print(
            "[RAG] Metadata已保存：",
            self.metadata_file
        )

        print(
            "===================================="
        )

    # ========================================================
    # 从磁盘加载RAG Index
    # ========================================================

    def load_index(
        self
    ):

        print(
            "\n========== RAG Load Index =========="
        )


        try:

            # ------------------------------------------------
            # 1. 加载Chunks
            # ------------------------------------------------

            with open(
                self.chunks_file,
                "r",
                encoding="utf-8"
            ) as f:

                self.chunks = (
                    json.load(f)
                )


            # ------------------------------------------------
            # 2. 加载Embeddings
            # ------------------------------------------------

            self.chunk_embeddings = (
                np.load(
                    self.embeddings_file
                )
            )


            print(
                "[RAG] 已从磁盘加载Index"
            )

            print(
                "[RAG] Chunk数量：",
                len(self.chunks)
            )

            print(
                "[RAG] Embedding数量：",
                len(
                    self.chunk_embeddings
                )
            )

            print(
                "===================================="
            )


            return True


        except Exception as e:

            print(
                "[RAG] Index加载失败：",
                e
            )

            return False
        
    # ========================================================
    # 检查磁盘Index是否仍然有效
    # ========================================================

    def index_is_valid(
        self,
        current_hash
    ):

        # ----------------------------------------------------
        # 三个持久化文件必须全部存在
        # ----------------------------------------------------

        if not self.chunks_file.exists():

            return False


        if not self.embeddings_file.exists():

            return False


        if not self.metadata_file.exists():

            return False


        try:

            with open(
                self.metadata_file,
                "r",
                encoding="utf-8"
            ) as f:

                metadata = (
                    json.load(f)
                )


            saved_hash = metadata.get(
                "knowledge_hash"
            )


            # ------------------------------------------------
            # 当前知识库Hash
            # 和建立Index时的Hash相同
            #
            # → Index仍然有效
            # ------------------------------------------------

            return (
                saved_hash
                ==
                current_hash
            )


        except Exception as e:

            print(
                "[RAG] Metadata读取失败：",
                e
            )

            return False

    # ========================================================
    # 4. 完整建立知识库
    # ========================================================

    def build_knowledge_base(self):

        print(
            "\n========================================"
        )

        print(
            "       Building RAG Knowledge Base"
        )

        print(
            "========================================"
        )


        # 读取项目文件
        self.documents = (
            self.load_documents()
        )


        # Chunk
        self.chunks = (
            self.chunk_documents(
                self.documents
            )
        )


        # Embedding Index
        self.build_index()


        print(
            "\n[RAG] 知识库建立完成"
        )

        print(
            f"[RAG] Documents："
            f"{len(self.documents)}"
        )

        print(
            f"[RAG] Chunks："
            f"{len(self.chunks)}"
        )

    # ========================================================
    # 初始化RAG Index
    #
    # 情况1：
    # 知识库没变化 + Index存在
    #       ↓
    # 直接load
    #
    # 情况2：
    # 第一次运行 / 文件变化 / Index损坏
    #       ↓
    # 重新build
    #       ↓
    # save
    # ========================================================

    def initialize_index(
        self
    ):

        print(
            "\n========================================"
        )

        print(
            "       Initializing RAG Index"
        )

        print(
            "========================================"
        )


        # ----------------------------------------------------
        # 1. 计算当前知识库Hash
        # ----------------------------------------------------

        current_hash = (
            self.calculate_knowledge_base_hash()
        )


        print(
            "[RAG] 当前知识库Hash：",
            current_hash[:16],
            "..."
        )


        # ----------------------------------------------------
        # 2. 检查已有Index
        # ----------------------------------------------------

        if self.index_is_valid(
            current_hash
        ):

            print(
                "[RAG] 知识库没有变化"
            )

            print(
                "[RAG] 尝试直接加载持久化Index"
            )


            if self.load_index():

                print(
                    "[RAG] 持久化Index加载成功"
                )

                return


            print(
                "[RAG] 持久化Index损坏，"
                "重新建立"
            )


        else:

            print(
                "[RAG] 没有有效Index"
                "或知识库已经发生变化"
            )


        # ----------------------------------------------------
        # 3. 重新建立知识库
        # ----------------------------------------------------

        self.build_knowledge_base()


        # ----------------------------------------------------
        # 4. 有有效Chunk和Embedding才保存
        # ----------------------------------------------------

        if (
            self.chunks
            and
            self.chunk_embeddings
            is not None
        ):

            self.save_index(
                current_hash
            )


    # ========================================================
    # 5. Retrieval
    #
    # 我们自己写的召回函数仍然保留。
    # ========================================================

    def retrieve(
        self,
        query: str,
        top_k: int = 6
    ):

        if (
            self.chunk_embeddings is None
            or
            not self.chunks
        ):

            return []


        # ----------------------------------------------------
        # Query → Embedding
        # ----------------------------------------------------

        query_embedding = (
            self.embedding_model.encode(
                [query],
                normalize_embeddings=True
            )[0]
        )


        # ----------------------------------------------------
        # Cosine Similarity
        #
        # 因为向量已经normalize，
        # 所以点积就是Cosine Similarity。
        # ----------------------------------------------------

        scores = np.dot(
            self.chunk_embeddings,
            query_embedding
        )


        # ----------------------------------------------------
        # Top-K
        # ----------------------------------------------------

        top_indices = np.argsort(
            scores
        )[::-1][:top_k]


        results = []


        for index in top_indices:

            chunk = self.chunks[
                index
            ]


            results.append(
                {
                    "source":
                        chunk["source"],

                    "chunk_id":
                        chunk["chunk_id"],

                    "text":
                        chunk["text"],

                    "score":
                        float(scores[index])
                }
            )


        return results


    # ========================================================
    # 6. Rerank
    #
    # 我们自己组织的重排Pipeline仍然保留。
    # ========================================================

    def rerank(
        self,
        query: str,
        retrieved_documents: list,
        top_k: int = 3
    ):

        if not retrieved_documents:
            return []


        # ----------------------------------------------------
        # CrossEncoder输入：
        #
        # [
        #   (query, chunk1),
        #   (query, chunk2),
        #   ...
        # ]
        # ----------------------------------------------------

        pairs = [

            (
                query,
                document["text"]
            )

            for document
            in retrieved_documents
        ]


        rerank_scores = (
            self.reranker.predict(
                pairs
            )
        )


        reranked_results = []


        for document, score in zip(
            retrieved_documents,
            rerank_scores
        ):

            reranked_results.append(
                {
                    "source":
                        document["source"],

                    "chunk_id":
                        document["chunk_id"],

                    "text":
                        document["text"],

                    "score":
                        float(score)
                }
            )


        # ----------------------------------------------------
        # 从高到低重新排序
        # ----------------------------------------------------

        reranked_results.sort(
            key=lambda x: x["score"],
            reverse=True
        )


        return reranked_results[
            :top_k
        ]


    # ========================================================
    # 7. Generate
    # ========================================================

    async def generate(
        self,
        query: str,
        documents: list
    ):

        # ----------------------------------------------------
        # 没检索到内容
        # ----------------------------------------------------

        if not documents:

            messages = [

                {
                    "role": "system",

                    "content": (
                        "你是智能家居项目知识库助手。"
                        "当前知识库没有检索到"
                        "能够支持回答的内容。"
                        "请明确告诉用户"
                        "当前知识库中没有足够信息，"
                        "不要编造项目实现。"
                    )
                },

                {
                    "role": "user",
                    "content": query
                }
            ]


            return await self.llm.ainvoke(
                messages
            )


        # ----------------------------------------------------
        # 构造Context
        #
        # 这里把source一起交给LLM。
        # ----------------------------------------------------

        context_parts = []


        for index, document in enumerate(
            documents,
            start=1
        ):

            context_parts.append(

                f"[资料 {index}]\n"
                f"来源："
                f"{document['source']}\n"
                f"内容：\n"
                f"{document['text']}"
            )


        context = "\n\n".join(
            context_parts
        )


        # ----------------------------------------------------
        # Prompt
        # ----------------------------------------------------

        messages = [

            {
                "role": "system",

                "content": (
                    "你是智能家居项目知识库助手。\n\n"

                    "回答时优先依据下面提供的"
                    "真实项目资料。\n\n"

                    "要求：\n"

                    "1. 不要编造项目中不存在的"
                    "函数、文件、设备节点或实现。\n"

                    "2. 如果资料不足，明确说明"
                    "知识库资料不足。\n"

                    "3. 如果能够确定来源，"
                    "回答时可以说明相关文件名。\n"

                    "4. 用户询问代码流程时，"
                    "结合检索到的代码解释。\n\n"

                    "以下是检索到的项目资料：\n\n"

                    f"{context}"
                )
            },

            {
                "role": "user",
                "content": query
            }
        ]


        response = await self.llm.ainvoke(
            messages
        )


        return response


    # ========================================================
    # 8. 完整RAG Pipeline
    # ========================================================

    async def ask(
        self,
        query: str
    ):

        print(
            "\n========== RAG Pipeline =========="
        )


        # ----------------------------------------------------
        # Retrieval
        # ----------------------------------------------------

        retrieved = self.retrieve(
            query,
            top_k=6
        )


        print(
            "\n[RAG] Retrieval Top-K："
        )


        for document in retrieved:

            print(
                f"\nscore="
                f"{document['score']:.4f}"
            )

            print(
                "source=",
                document["source"]
            )

            print(
                "chunk_id=",
                document["chunk_id"]
            )


        # ----------------------------------------------------
        # Rerank
        # ----------------------------------------------------

        reranked = self.rerank(
            query,
            retrieved,
            top_k=3
        )


        print(
            "\n[RAG] Rerank Top-K："
        )


        for document in reranked:

            print(
                f"\nscore="
                f"{document['score']:.4f}"
            )

            print(
                "source=",
                document["source"]
            )

            print(
                "chunk_id=",
                document["chunk_id"]
            )


        # ----------------------------------------------------
        # Generate
        # ----------------------------------------------------

        response = await self.generate(
            query,
            reranked
        )


        print(
            "\n[RAG] 回答生成完成"
        )

        print(
            "=================================="
        )


        return response