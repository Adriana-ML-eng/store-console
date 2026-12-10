import csv
import io
import os
import sqlite3
import subprocess
import sys
import tempfile
import unittest
from contextlib import closing
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROGRAM = ROOT / "build" / ("store-console.exe" if os.name == "nt" else "store-console")


EMPTY_STORE = """SHOP_DATA 1 1
[categories: id, name]

[products: id, category_id, model]

[variants: id, product_id, color, size, price_kopecks, stock]

[customers: id, name, email]

[orders: id, customer_id, created_at]

[order_items: order_id, variant_id, quantity, unit_price_kopecks]

[stock_movements: id, variant_id, order_id_or_0, kind, delta, before, after, created_at]

END
"""


def read_table(path, table):
    text = path.read_text(encoding="utf-8")
    section = text.split(f"\n[{table}: ", 1)[1].split("\n", 1)[1]
    rows = []
    for row in csv.reader(io.StringIO(section), delimiter="\t", escapechar="\\", doublequote=False):
        if not row:
            break
        rows.append(row)
    return rows


class StoreTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.receipt = self.folder / "receipts" / "receipt_1.txt"
        self.export = self.folder / "shop.txt"
        # Эти сценарии используют свой небольшой каталог с известными ценами и ID.
        self.data = self.folder / "shop-data.txt"
        self.data.write_text(EMPTY_STORE, encoding="utf-8", newline="\n")
        self.menu(1, "Обувь", 2, 1, "Лоферы",
                  3, 1, "Чёрный", "42", "350,50", 3, 1, "Белый", "42", "100",
                  7, 1, 10, 5, "Анна Иванова", "anna@example.com")

    def menu(self, *answers, error=None):
        result = subprocess.run(
            [PROGRAM], cwd=self.folder, input="\n".join(map(str, (*answers, 0))) + "\n",
            capture_output=True, encoding="utf-8", timeout=10, check=True,
        )
        if error is None:
            self.assertEqual(result.stderr, "")
        else:
            self.assertIn(error, result.stderr)
        return result.stdout

    def snapshot(self):
        # Выгрузка включает все семь таблиц в порядке ID.
        self.assertIn("Выгрузка сохранена", self.menu(14))
        return self.export.read_bytes()

    def rows(self, table):
        return read_table(self.data, table)

    def test_upgrade_preserves_existing_stock_and_receipt(self):
        self.menu(10, 1, 1, 2, 0)
        receipt = self.receipt.read_bytes()
        self.menu(1, "Сумки", 2, 2, "Сумка Jackie", 3, 2, "Бордовый", "Средняя", "123")
        text = self.data.read_text(encoding="utf-8").replace("SHOP_DATA 1 1", "SHOP_DATA 1 0", 1)
        self.data.write_text(text, encoding="utf-8", newline="\n")
        self.menu(12, 1)
        self.assertEqual(self.receipt.read_bytes(), receipt)
        variants = self.rows("variants")
        self.assertEqual([row[4:] for row in variants if row[0] in ("1", "3")],
                         [["35050", "8"], ["12300", "0"]])
        self.assertEqual(len(variants), 14)
        before = self.snapshot()
        self.assertEqual(self.snapshot(), before)

    def test_purchase_rollback_and_restart(self):
        self.assertIn("Покупка №1 оформлена", self.menu(10, 1, 1, 2, 0))
        receipt = self.receipt.read_text(encoding="utf-8")
        for expected in ("Анна Иванова", "2 шт. × 350,50 ₽ = 701,00 ₽", "10 → 8 шт."):
            self.assertIn(expected, receipt)
        self.assertEqual([row[5] for row in self.rows("variants")], ["8", "0"])
        self.assertEqual([(row[4], row[2]) for row in self.rows("stock_movements")],
                         [("10", "0"), ("-2", "1")])
        before = self.snapshot()
        # Вариант 1 уже списан внутри транзакции к моменту отказа по варианту 2.
        self.menu(10, 1, 1, 2, 2, 1, 0, error="Недостаточно товара для варианта №2")
        self.assertEqual(self.snapshot(), before)
        after_restart = self.menu(9, 1, 11, 1, 12, 1)
        self.assertIn("Остаток: 8 шт.", after_restart)
        self.assertIn(receipt, after_restart)
        self.assertEqual(self.receipt.read_text(encoding="utf-8"), receipt)

    def test_repeated_variant_becomes_one_order_line(self):
        self.menu(7, 2, 1)
        self.assertIn("Покупка №1 оформлена", self.menu(10, 1, 2, 1, 1, 1, 1, 2, 0))
        self.assertEqual([row[1:3] for row in self.rows("order_items")],
                         [["1", "3"], ["2", "1"]])
        self.assertEqual([(row[1], row[4]) for row in self.rows("stock_movements") if row[3] == "sale"],
                         [("1", "-3"), ("2", "-1")])
        self.assertIn("Итого: 1151,50 ₽", self.receipt.read_text(encoding="utf-8"))

    def test_retry_receipt_and_export(self):
        self.menu(10, 1, 1, 2, 0)
        original = self.receipt.read_bytes()
        exported = self.snapshot()
        for target in (self.receipt, self.export):
            for suffix in (".tmp", ".tmp.0"):
                leftover = target.with_name(target.name + suffix)
                leftover.mkdir()
                (leftover / "content").write_bytes(b"unfinished")
            target.write_bytes(b"old version")
        result = self.menu(12, 1, 14)
        self.assertIn("Чек сохранён", result)
        self.assertIn("Выгрузка сохранена", result)
        self.assertEqual(self.receipt.read_bytes(), original)
        self.assertEqual(self.export.read_bytes(), exported)
        for target in (self.receipt, self.export):
            self.assertEqual((target.parent / (target.name + ".tmp.0") / "content").read_bytes(),
                             b"unfinished")

    def test_history_uses_prices_at_sale(self):
        self.assertIn("Покупок пока нет.", self.menu(11, 1))
        self.menu(11, 2, error="Покупатель не найден")
        self.menu(7, 2, 1, 10, 1, 1, 2, 2, 1, 0)
        text = self.data.read_text(encoding="utf-8")
        self.data.write_text(text.replace("\t35050\t8\n", "\t99999\t8\n"), encoding="utf-8", newline="\n")
        self.menu(10, 1, 1, 1, 0)
        history = self.menu(11, 1)
        for number, total in ((1, "801,00 ₽"), (2, "999,99 ₽")):
            self.assertRegex(history, rf"Покупка №{number} · [^\n]+ · {total}")
            self.assertIn("Итого: " + total, self.menu(12, number))

    def test_price_input(self):
        for size, price in enumerate(("350,5", "350.50", "350,50"), start=43):
            self.menu(3, 1, "Чёрный", size, price)
        for price in ("350,", "350,501", "350,5шт", "+350", "92233720368547758,08"):
            self.menu(3, 1, "Чёрный", 46, price, error="Ошибка:")
        self.menu(3, 1, "Чёрный", 46, "92233720368547758,07")
        self.assertEqual([row[4] for row in self.rows("variants") if int(row[0]) > 2],
                         ["35050", "35050", "35050", "9223372036854775807"])

    def test_guided_sale_and_cancel(self):
        before = self.snapshot()
        screen = self.menu("?", "", 99, 1, 23, 1, "два", 2, "/")
        for hint in ("ВСЕ ОПЕРАЦИИ", "Выберите номер покупателя из списка",
                     "Анна Иванова", "Такого номера в списке нет", "Введите целое число",
                     "Лоферы", "на складе 10 шт.", "В корзине на 701,00 ₽"):
            self.assertIn(hint, screen)
        self.assertEqual(self.snapshot(), before)
        self.assertIn("Чеков пока нет", self.menu(12))
        self.assertIn("Покупка №1 оформлена", self.menu("", 1, 1, 2, 0))
        choices = self.menu(12, "/")
        self.assertIn("ПОСЛЕДНИЕ ЧЕКИ", choices)
        self.assertIn("Анна Иванова", choices)
        self.assertIn("701,00 ₽", choices)

    def test_write_off_stock(self):
        before = self.snapshot()
        self.assertIn("Недостаточно товара", self.menu(8, 1, 11))
        self.assertEqual(self.snapshot(), before)
        self.assertIn("Остаток: 0 шт.", self.menu(8, 1, 10))
        self.assertEqual([(row[4], row[6]) for row in self.rows("stock_movements")],
                         [("10", "10"), ("-10", "0")])

    def test_two_registers_cannot_write_the_same_store(self):
        before = self.data.read_bytes()
        with subprocess.Popen([PROGRAM], cwd=self.folder, stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE) as first:
            try:
                # Первое окно выводит меню только после открытия хранилища.
                self.assertTrue(first.stdout.readline())
                second = subprocess.run([PROGRAM], cwd=self.folder, input="7\n1\n5\n0\n",
                                        capture_output=True, encoding="utf-8", timeout=10)
                self.assertEqual(second.returncode, 1)
                self.assertIn("другом окне", second.stderr)
                self.assertEqual(self.data.read_bytes(), before)
            finally:
                first.kill()
                first.communicate(timeout=10)
        self.assertIn("Остаток: 10 шт.", self.menu(9, 1))

    def test_incomplete_file_is_not_overwritten(self):
        incomplete = self.data.read_bytes().removesuffix(b"END\n")
        self.data.write_bytes(incomplete)
        run = subprocess.run([PROGRAM], cwd=self.folder, input="0\n", capture_output=True,
                             encoding="utf-8", timeout=10)
        self.assertEqual(run.returncode, 1)
        self.assertIn("Не удалось прочитать shop-data.txt", run.stderr)
        self.assertEqual(self.data.read_bytes(), incomplete)


class StarterCatalogTest(unittest.TestCase):
    def test_first_purchase_and_restart(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            def run(answers):
                result = subprocess.run([PROGRAM], cwd=folder, input=answers, capture_output=True,
                                        encoding="utf-8", timeout=10, check=True)
                self.assertEqual(result.stderr, "")
                return result.stdout

            # Команда продажи на новой базе сразу регистрирует первого покупателя.
            screen = run("10\nАнна\nanna@example.com\n1\n1\n0\n0\n")
            self.assertIn("Регистрация покупателя", screen)
            self.assertIn("Покупка №1 оформлена", screen)
            run("0\n")
            data = folder / "shop-data.txt"
            self.assertEqual(len(read_table(data, "categories")), 4)
            self.assertEqual(len(read_table(data, "products")), 8)
            self.assertEqual(len(read_table(data, "variants")), 12)
            self.assertEqual(read_table(data, "variants")[0][5], "2")
            self.assertEqual(sum(row[3] == "receipt" for row in read_table(data, "stock_movements")), 12)
            self.assertFalse((folder / "shop.db").exists())
            receipt = (folder / "receipts/receipt_1.txt").read_text(encoding="utf-8")
            self.assertIn("Сумка Jackie", receipt)
            self.assertIn("165000,00 ₽", receipt)
            self.assertIn("Анна", receipt)


class MigrationTest(unittest.TestCase):
    def test_legacy_purchase_and_stock_survive_migration_and_restart(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            source = folder / "shop.db"
            with closing(sqlite3.connect(source)) as db:
                db.executescript("""
                    PRAGMA user_version=1;
                    CREATE TABLE categories (id INTEGER PRIMARY KEY, name TEXT);
                    CREATE TABLE products (id INTEGER PRIMARY KEY, category_id INTEGER, model TEXT);
                    CREATE TABLE variants (id INTEGER PRIMARY KEY, product_id INTEGER, color TEXT, size TEXT,
                                           price INTEGER, stock INTEGER);
                    CREATE TABLE customers (id INTEGER PRIMARY KEY, name TEXT, email TEXT);
                    CREATE TABLE orders (id INTEGER PRIMARY KEY, customer_id INTEGER, created_at TEXT);
                    CREATE TABLE order_items (order_id INTEGER, variant_id INTEGER, quantity INTEGER,
                                              unit_price INTEGER);
                    CREATE TABLE stock_movements (id INTEGER PRIMARY KEY, variant_id INTEGER,
                                                  order_id INTEGER, kind TEXT, delta INTEGER,
                                                  stock_before INTEGER, stock_after INTEGER, created_at TEXT);
                    INSERT INTO categories VALUES (3, 'Обувь');
                    INSERT INTO products VALUES (6, 3, 'Лоферы');
                    INSERT INTO variants VALUES (7, 6, 'Чёрный', '42', 45000, 8);
                    INSERT INTO orders VALUES (12, 8, '2026-12-09T21:35:21Z');
                    INSERT INTO order_items VALUES (12, 7, 2, 35050);
                    INSERT INTO stock_movements VALUES (13, 7, NULL, 'receipt', 10, 0, 10, '2026-12-09T21:30:00Z');
                    INSERT INTO stock_movements VALUES (14, 7, 12, 'sale', -2, 10, 8, '2026-12-09T21:35:21Z');
                """)
                db.execute("INSERT INTO customers VALUES (8, ?, ?)", ('Анна "А" \\ Иванова', "anna@example.com"))
                db.commit()
            old_bytes = source.read_bytes()
            script = ROOT / "tools" / "migrate_shop.py"
            command = [sys.executable, "-X", "utf8", script, source]
            subprocess.run(command, capture_output=True, check=True, timeout=10)
            data = folder / "shop-data.txt"
            before = data.read_bytes()
            retry = subprocess.run(command, capture_output=True, timeout=10)
            self.assertEqual(retry.returncode, 1)
            self.assertEqual(data.read_bytes(), before)

            def menu(answers):
                result = subprocess.run([PROGRAM], cwd=folder, input=answers, encoding="utf-8",
                                        capture_output=True, check=True, timeout=10)
                self.assertEqual(result.stderr, "")
                return result.stdout

            output = menu("9\n7\n12\n12\n0\n")
            for expected in ('Остаток: 8 шт.', 'Анна "А" \\ Иванова', 'Итого: 701,00 ₽', '10 → 8'):
                self.assertIn(expected, output)
            receipt = folder / "receipts/receipt_12.txt"
            original_receipt = receipt.read_bytes()
            self.assertIn("Покупка №13 оформлена", menu("10\n8\n7\n1\n0\n0\n"))
            self.assertIn("Остаток: 7 шт.", menu("9\n7\n12\n12\n0\n"))
            self.assertEqual(receipt.read_bytes(), original_receipt)
            self.assertEqual(source.read_bytes(), old_bytes)


if __name__ == "__main__":
    unittest.main(verbosity=2)
