import asyncio
from typing import Optional

from PySide6.QtCore import QObject, Signal
from bleak import BleakClient, BleakScanner

DEVICE_NAME = "MiSL-Glove"
CHARACTERISTIC_UUID = "abcd1234-5678-90ab-cdef-1234567890ab"


class BLEWorker(QObject):
    live_received = Signal(float)
    save_received = Signal(float)
    status_received = Signal(str)
    log_received = Signal(str)
    connected_changed = Signal(bool)
    finished = Signal()

    def __init__(self) -> None:
        super().__init__()
        self._stop_event: Optional[asyncio.Event] = None
        self._client: Optional[BleakClient] = None

    def run(self) -> None:
        asyncio.run(self._main())

    async def _main(self) -> None:
        self._stop_event = asyncio.Event()

        try:
            self.log_received.emit("Scanning for BLE device...")
            device = await self._find_device()
            if device is None:
                self.log_received.emit("MiSL-Glove not found.")
                self.connected_changed.emit(False)
                return

            self.log_received.emit(f"Found device: {device.name}")
            async with BleakClient(device) as client:
                self._client = client
                self.connected_changed.emit(True)
                self.log_received.emit("BLE connected.")

                await client.start_notify(
                    CHARACTERISTIC_UUID,
                    self._notification_handler
                )

                self.log_received.emit("Listening for SAVE / STATUS packets...")
                await self._stop_event.wait()

                await client.stop_notify(CHARACTERISTIC_UUID)

        except Exception as e:
            self.log_received.emit(f"BLE error: {e}")
        finally:
            self.connected_changed.emit(False)
            self.finished.emit()

    async def _find_device(self):
        devices = await BleakScanner.discover(timeout=5.0)
        for d in devices:
            if d.name == DEVICE_NAME:
                return d
        return None

    def _notification_handler(self, sender, data: bytearray) -> None:
        try:
            message = data.decode("utf-8").strip()
        except Exception:
            self.log_received.emit(f"Invalid packet: {data!r}")
            return

        if message.startswith("LIVE:"):
            try:
                value = float(message.split(":", 1)[1])
                self.live_received.emit(value)
            except ValueError:
                self.log_received.emit(f"Invalid LIVE value: {message}")

        elif message.startswith("SAVE:"):
            try:
                value = float(message.split(":", 1)[1])
                self.save_received.emit(value)
                self.log_received.emit(f"SAVE received: {value:.2f} mm")
            except ValueError:
                self.log_received.emit(f"Invalid SAVE value: {message}")

        elif message.startswith("STATUS:"):
            status = message.split(":", 1)[1]
            self.status_received.emit(status)
            self.log_received.emit(f"STATUS: {status}")

        else:
            self.log_received.emit(f"Unknown packet: {message}")

    def stop(self) -> None:
        if self._stop_event is not None:
            self._stop_event.set()