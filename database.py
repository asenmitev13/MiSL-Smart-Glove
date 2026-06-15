import sqlite3
from datetime import datetime

DB_NAME = "measurements.db"


def init_db():
    with sqlite3.connect(DB_NAME) as conn:
        conn.execute("""
            CREATE TABLE IF NOT EXISTS measurements (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                name TEXT,
                value REAL NOT NULL,
                source TEXT NOT NULL DEFAULT 'BLE',
                created_at TEXT NOT NULL
            )
        """)


def save_measurement(value: float, name: str = "", source: str = "BLE"):
    clean_name = name.strip() or "Unnamed"

    with sqlite3.connect(DB_NAME) as conn:
        conn.execute("""
            INSERT INTO measurements (name, value, source, created_at)
            VALUES (?, ?, ?, ?)
        """, (
            clean_name,
            value,
            source,
            datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        ))


def get_measurements(search_text: str = ""):
    search_text = search_text.strip()

    with sqlite3.connect(DB_NAME) as conn:
        cur = conn.cursor()

        if search_text:
            pattern = f"%{search_text}%"
            cur.execute("""
                SELECT id, name, value, source, created_at
                FROM measurements
                WHERE name LIKE ?
                   OR created_at LIKE ?
                   OR CAST(value AS TEXT) LIKE ?
                ORDER BY id DESC
            """, (pattern, pattern, pattern))
        else:
            cur.execute("""
                SELECT id, name, value, source, created_at
                FROM measurements
                ORDER BY id DESC
            """)

        return cur.fetchall()


def update_measurement_name(measurement_id: int, name: str):
    with sqlite3.connect(DB_NAME) as conn:
        conn.execute("""
            UPDATE measurements
            SET name = ?
            WHERE id = ?
        """, (name.strip(), measurement_id))


def delete_measurement(measurement_id: int):
    with sqlite3.connect(DB_NAME) as conn:
        conn.execute(
            "DELETE FROM measurements WHERE id = ?",
            (measurement_id,)
        )


def delete_all_measurements():
    with sqlite3.connect(DB_NAME) as conn:
        conn.execute("DELETE FROM measurements")