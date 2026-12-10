import os
import sqlite3
import subprocess
import tempfile
import unittest
from contextlib import closing
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROGRAM = ROOT / "build" / ("store-console.exe" if os.name == "nt" else "store-console")


class StoreTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.receipt = self.folder / "receipts" / "receipt_1.txt"
        self.export = self.folder / "shop.txt"
        # Эти сценарии используют свой небольшой каталог с известными ценами и ID.
        with closing(sqlite3.connect(self.folder / "shop.db")) as db:
            db.execute("PRAGMA user_version = 1")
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

    def rows(self, sql):
        with closing(sqlite3.connect(self.folder / "shop.db")) as db:
            return db.execute(sql).fetchall()

    def test_upgrade_preserves_existing_stock_and_receipt(self):
        self.menu(10, 1, 1, 2, 0)
        receipt = self.receipt.read_bytes()
        self.menu(1, "Сумки", 2, 2, "Сумка Jackie", 3, 2, "Бордовый", "Средняя", "123")
        with closing(sqlite3.connect(self.folder / "shop.db")) as db:
            db.execute("PRAGMA user_version = 0")
        self.menu(12, 1)
        self.assertEqual(self.receipt.read_bytes(), receipt)
        self.assertEqual(self.rows("SELECT price, stock FROM variants WHERE id IN (1, 3) ORDER BY id"),
                         [(35050, 8), (12300, 0)])
        self.assertEqual(self.rows("SELECT count(*) FROM variants"), [(14,)])
        before = self.snapshot()
        self.assertEqual(self.snapshot(), before)

    def test_purchase_rollback_and_restart(self):
        self.assertIn("Покупка №1 оформлена", self.menu(10, 1, 1, 2, 0))
        receipt = self.receipt.read_text(encoding="utf-8")
        for expected in ("Анна Иванова", "2 шт. × 350,50 ₽ = 701,00 ₽", "10 → 8 шт."):
            self.assertIn(expected, receipt)
        self.assertEqual(self.rows("SELECT stock FROM variants ORDER BY id"), [(8,), (0,)])
        self.assertEqual(self.rows("SELECT delta, order_id FROM stock_movements ORDER BY id"),
                         [(10, None), (-2, 1)])
        before = self.snapshot()
        # Вариант 1 уже списан внутри транзакции к моменту отказа по варианту 2.
        self.menu(10, 1, 1, 2, 2, 1, 0, error="Недостаточно товара для варианта №2")
        self.assertEqual(self.snapshot(), before)
        after_restart = self.menu(9, 1, 11, 1, 12, 1)
        self.assertIn("Остаток: 8 шт.", after_restart)
        self.assertIn(receipt, after_restart)
        self.assertEqual(self.receipt.read_text(encoding="utf-8"), receipt)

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
        with closing(sqlite3.connect(self.folder / "shop.db")) as db:
            db.execute("UPDATE variants SET price = 99999 WHERE id = 1")
            db.commit()
        self.menu(10, 1, 1, 1, 0)
        history = self.menu(11, 1)
        for number, total in ((1, "801,00 ₽"), (2, "999,99 ₽")):
            self.assertRegex(history, rf"Покупка №{number} · [^\n]+ · {total}")
            self.assertIn("Итого: " + total, self.menu(12, number))

    def test_price_input(self):
        for size, price in enumerate(("350,5", "350.50", "350,50"), start=43):
            self.menu(3, 1, "Чёрный", size, price)
        for price in ("350,", "350,501", "92233720368547758,08"):
            self.menu(3, 1, "Чёрный", 46, price, error="Ошибка:")
        self.assertEqual(self.rows("SELECT price FROM variants WHERE id > 2 ORDER BY id"),
                         [(35050,), (35050,), (35050,)])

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
        self.assertEqual(self.rows("SELECT delta, stock_after FROM stock_movements ORDER BY id"),
                         [(10, 10), (-10, 0)])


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
            with closing(sqlite3.connect(folder / "shop.db")) as db:
                self.assertEqual(db.execute("SELECT count(*) FROM categories").fetchone(), (4,))
                self.assertEqual(db.execute("SELECT count(*) FROM products").fetchone(), (8,))
                self.assertEqual(db.execute("SELECT count(*) FROM variants").fetchone(), (12,))
                self.assertEqual(db.execute("SELECT stock FROM variants WHERE id=1").fetchone(), (2,))
                self.assertEqual(db.execute("SELECT count(*) FROM stock_movements WHERE kind='receipt'").fetchone(), (12,))
            receipt = (folder / "receipts/receipt_1.txt").read_text(encoding="utf-8")
            self.assertIn("Сумка Jackie", receipt)
            self.assertIn("165000,00 ₽", receipt)
            self.assertIn("Анна", receipt)


if __name__ == "__main__":
    unittest.main(verbosity=2)
