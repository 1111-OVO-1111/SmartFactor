# SmartFactor — 基于 i.MX6ULL 的智能家居监测与 AI 控制系统

嵌入式 Linux 全栈实践项目：自行编写内核驱动采集传感器数据，经 TCP 上传至 Qt 上位机，
并接入一套 Python Agent，用自然语言完成设备控制与数据问答。

## 系统架构

```
┌───────────────────────────┐
│  Qt 上位机 (server/client) │  C++ / Qt 6
└─────────────┬─────────────┘
              │ TCP
┌─────────────┴─────────────┐
│  Python Agent              │  LangGraph / RAG / MCP
│  意图路由 · 工具调用 · 记忆  │
└─────────────┬─────────────┘
              │ TCP
┌─────────────┴─────────────┐
│  i.MX6ULL Pro (Linux)      │
│  自写字符设备驱动           │  C / Linux Kernel Module
└───────────────────────────┘
```

## 目录结构

| 目录 | 说明 |
|---|---|
| `smart_factor_driver/` | 5 个 Linux 字符设备驱动 |
| `smart_factor_server/` | Qt6 服务端：数据接收、存储、界面展示 |
| `smart_factor_client/` | Qt6 控制端：多线程传感器轮询与界面控制 |
| `smart_factor_agent/` | 自然语言控制 Agent |

## 驱动模块

| 模块 | 硬件 | 类型 |
|---|---|---|
| `led` | LED | GPIO 输出 |
| `DHT11` | 温湿度传感器 | 单总线时序 |
| `SR04` | 超声波测距 | GPIO 输入 / 输出 |
| `sg90` | 舵机 | PWM |
| `light` | 光敏电阻 | ADC |

编译与加载（以 led 为例）：

```bash
cd smart_factor_driver/led
make
sudo insmod leddrv.ko
```

## 上位机（Qt 6）

用 Qt Creator 打开对应工程，选择 `Desktop Qt 6.x MinGW 64-bit` 构建：

- `smart_factor_server/smart_home_server.pro`
- `smart_factor_client/smart_home_client.pro`

## Agent 模块

| 文件 | 职责 |
|---|---|
| `graph_builder.py` / `nodes.py` | LangGraph 状态机编排 |
| `router.py` | 意图路由 |
| `rag_manager.py` | 知识库向量检索 |
| `mcp_manager.py` | MCP 工具注册与调用 |
| `memory_manager.py` | 短期 / 长期记忆 |
| `safety.py` | 工具调用护栏 |
| `agent_tcp.py` | 与上位机的 TCP 通信 |

运行前需自行配置所选模型服务的 API Key（不随仓库提交）。

## 说明

个人学习项目，用于打通「内核驱动 → 应用通信 → 上位机 → AI Agent」的完整链路。
