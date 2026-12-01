import sqlite3
from pathlib import Path
from datetime import datetime, timedelta
from contextlib import closing


# 必须指向正在运行的 Qt Server 使用的数据库
DB_PATH = Path(
            "C:/Users/Administrator/Desktop/"
            "smart_home_Qt/smart_home_server/build/"
            "Desktop_Qt_6_11_1_MinGW_64_bit_Debug/debug/th_data.db"
)

TIME_FORMAT = "%Y-%m-%d %H:%M:%S"

# 初始约定：最新记录超过 5 秒，就不当作当前数据
FRESH_SECONDS = 5

# 历史查询：在目标时间前后 60 秒内找最近记录
HISTORY_WINDOW_SECONDS = 60


def open_database():
    """以只读方式连接数据库，不会创建或修改数据库。"""
    return sqlite3.connect(
        DB_PATH.as_uri() + "?mode=ro",
        uri=True,
        timeout=3,
    )


def get_latest_temperature_humidity() -> dict:
    """查询最新插入的温湿度记录，并判断是否过期。"""
    try:
        with closing(open_database()) as connection:
            row = connection.execute(
                """
                SELECT temperature, humidity, time
                FROM th_data
                ORDER BY id DESC
                LIMIT 1
                """
            ).fetchone()
    except sqlite3.Error as error:
        return {
            "ok": False,
            "error": "database_error",
            "message": str(error),
        }

    if row is None:
        return {
            "ok": False,
            "error": "no_data",
            "message": "数据库中还没有温湿度记录。",
        }

    temperature, humidity, recorded_at = row

    try:
        record_time = datetime.strptime(recorded_at, TIME_FORMAT)
    except (ValueError, TypeError):
        return {
            "ok": False,
            "error": "invalid_record_time",
            "message": "最新记录的时间格式不正确。",
        }

    age_seconds = (datetime.now() - record_time).total_seconds()

    # 时间在未来，说明时间存在异常，也不能当成当前数据
    if age_seconds < 0:
        status = "clock_error"
    elif age_seconds <= FRESH_SECONDS:
        status = "fresh"
    else:
        status = "stale"

    return {
        "ok": True,
        "temperature": temperature,
        "humidity": humidity,
        "recorded_at": recorded_at,
        "age_seconds": round(age_seconds, 1),
        "status": status,
    }


def get_temperature_humidity_at(target_time: str) -> dict:
    """查询指定时间前后一分钟内，距离目标最近的记录。"""
    try:
        target = datetime.strptime(target_time, TIME_FORMAT)
    except (ValueError, TypeError):
        return {
            "ok": False,
            "error": "invalid_argument",
            "message": "时间格式必须是 YYYY-MM-DD HH:MM:SS。",
        }

    start_time = (
        target - timedelta(seconds=HISTORY_WINDOW_SECONDS)
    ).strftime(TIME_FORMAT)

    end_time = (
        target + timedelta(seconds=HISTORY_WINDOW_SECONDS)
    ).strftime(TIME_FORMAT)

    normalized_target = target.strftime(TIME_FORMAT)

    try:
        with closing(open_database()) as connection:
            row = connection.execute(
                """
                SELECT temperature, humidity, time
                FROM th_data
                WHERE time BETWEEN ? AND ?
                ORDER BY
                    ABS(julianday(time) - julianday(?)) ASC,
                    id DESC
                LIMIT 1
                """,
                (start_time, end_time, normalized_target),
            ).fetchone()
    except sqlite3.Error as error:
        return {
            "ok": False,
            "error": "database_error",
            "message": str(error),
        }

    if row is None:
        return {
            "ok": False,
            "error": "no_data",
            "target_time": normalized_target,
            "message": "目标时间前后一分钟内没有记录。",
        }

    temperature, humidity, recorded_at = row

    return {
        "ok": True,
        "temperature": temperature,
        "humidity": humidity,
        "target_time": normalized_target,
        "recorded_at": recorded_at,
    }


# 直接运行本文件时执行；被其他文件导入时不执行
if __name__ == "__main__":
    print("最新温湿度：")
    print(get_latest_temperature_humidity())

    print("\n指定时间的温湿度：")
    print(get_temperature_humidity_at("2026-09-24 18:39:50"))

    print("\n没有记录的时间：")
    print(get_temperature_humidity_at("2000-01-01 12:00:00"))