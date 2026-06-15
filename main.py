import sys

from PySide6.QtCore import QThread
from PySide6.QtWidgets import QApplication

from database import init_db
from ui_main import MainWindow
from ble_worker import BLEWorker


class AppController:
    def __init__(self, window: MainWindow):
        self.window = window
        self.ble_thread = None
        self.ble_worker = None

        self.window.connect_button.clicked.connect(self.start_ble)
        self.window.disconnect_button.clicked.connect(self.stop_ble)

    def start_ble(self):
        if self.ble_thread is not None:
            self.window.append_log("BLE already running.")
            return

        self.ble_thread = QThread()
        self.ble_worker = BLEWorker()
        self.ble_worker.moveToThread(self.ble_thread)

        self.ble_thread.started.connect(self.ble_worker.run)

        self.ble_worker.live_received.connect(self.window.set_live_value)
        self.ble_worker.save_received.connect(self.window.handle_save_value)
        self.ble_worker.status_received.connect(self.window.set_device_status)
        self.ble_worker.log_received.connect(self.window.append_log)
        self.ble_worker.connected_changed.connect(self.window.set_connected)

        self.ble_worker.finished.connect(self._cleanup_ble)
        self.ble_worker.finished.connect(self.ble_thread.quit)

        self.ble_thread.start()
        self.window.append_log("BLE worker started.")

    def stop_ble(self):
        if self.ble_worker is not None:
            self.window.append_log("Stopping BLE...")
            self.ble_worker.stop()
        else:
            self.window.append_log("BLE not running.")

    def _cleanup_ble(self):
        if self.ble_thread is not None:
            self.ble_thread.quit()
            self.ble_thread.wait()
            self.ble_thread.deleteLater()
            self.ble_thread = None

        if self.ble_worker is not None:
            self.ble_worker.deleteLater()
            self.ble_worker = None

        self.window.append_log("BLE worker stopped.")

    def shutdown(self):
        self.stop_ble()

        if self.ble_thread is not None:
            self.ble_thread.quit()
            self.ble_thread.wait()


if __name__ == "__main__":
    init_db()

    app = QApplication(sys.argv)

    window = MainWindow()
    controller = AppController(window)

    window.show()

    exit_code = app.exec()

    controller.shutdown()

    sys.exit(exit_code)