"""Переносит прежний shop.db в текстовое хранилище в той же папке."""

import argparse
import os
import sqlite3
import tempfile
from contextlib import closing
from pathlib import Path


TABLES = (
    ("categories", "id, name", "id"),
    ("products", "id, category_id, model", "id"),
    ("variants", "id, product_id, color, size, price AS price_kopecks, stock", "id"),
    ("customers", "id, name, email", "id"),
    ("orders", "id, customer_id, created_at", "id"),
    ("order_items", "order_id, variant_id, quantity, unit_price AS unit_price_kopecks",
     "order_id, variant_id"),
    ("stock_movements", "id, variant_id, coalesce(order_id, 0) AS order_id_or_0, kind, "
     "delta, stock_before AS before, stock_after AS after, created_at", "id"),
)


def field(value):
    if isinstance(value, str):
        return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'
    if isinstance(value, int):
        return str(value)
    raise ValueError(f"Недопустимый тип поля в базе: {type(value).__name__}.")


def migrate(source):
    source = source.resolve(strict=True)
    target = source.with_name("shop-data.txt")
    if target.exists():
        raise FileExistsError(f"Файл уже существует: {target}")

    with closing(sqlite3.connect(source.as_uri() + "?mode=ro", uri=True)) as db:
        db.execute("BEGIN")
        if db.execute("PRAGMA integrity_check").fetchall() != [("ok",)]:
            raise ValueError("Исходный файл SQLite повреждён.")
        if db.execute("PRAGMA foreign_key_check").fetchone():
            raise ValueError("В исходной базе есть ссылки на отсутствующие записи.")
        version = db.execute("PRAGMA user_version").fetchone()[0]
        counts = {}
        with tempfile.TemporaryDirectory(dir=target.parent) as temp:
            draft = Path(temp) / "shop-data.txt"
            with draft.open("w", encoding="utf-8", newline="\n") as out:
                out.write(f"SHOP_DATA 1 {version}\n")
                for table, columns, order in TABLES:
                    rows = db.execute(f"SELECT {columns} FROM {table} ORDER BY {order}")
                    header = ", ".join(column[0] for column in rows.description)
                    out.write(f"[{table}: {header}]\n")
                    counts[table] = 0
                    for row in rows:
                        out.write("\t".join(map(field, row)) + "\n")
                        counts[table] += 1
                    out.write("\n")
                out.write("END\n")
            # Публикуем готовый файл одним действием. Существующий файл не заменяется.
            os.link(draft, target)
    return target, counts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Путь к прежнему файлу shop.db")
    args = parser.parse_args()
    try:
        target, counts = migrate(args.source)
    except (OSError, sqlite3.Error, ValueError) as error:
        parser.exit(1, f"Перенос не выполнен. {error}\n")
    print(f"Сохранён {target}. Покупок: {counts['orders']}. Вариантов: {counts['variants']}.")


if __name__ == "__main__":
    main()
