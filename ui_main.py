import os

from PySide6.QtCore import Qt
from PySide6.QtGui import QPixmap
from PySide6.QtWidgets import (
    QWidget,
    QVBoxLayout,
    QHBoxLayout,
    QLabel,
    QPushButton,
    QLineEdit,
    QTextEdit,
    QTableWidget,
    QTableWidgetItem,
    QMessageBox,
    QHeaderView,
    QInputDialog,
)

from database import (
    get_measurements,
    save_measurement,
    update_measurement_name,
    delete_measurement,
    delete_all_measurements,
)


class MainWindow(QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("MiSL Glove Desktop")
        self.resize(1000, 700)

        self._build_ui()
        self.refresh_table()

    def _build_ui(self):
        root = QVBoxLayout(self)

        self.logo_label = QLabel()
        base_dir = os.path.dirname(os.path.abspath(__file__))
        logo_path = os.path.join(base_dir, "assets", "logo.png")
        pixmap = QPixmap(logo_path)

        if not pixmap.isNull():
            self.logo_label.setPixmap(
                pixmap.scaledToHeight(90, Qt.SmoothTransformation)
            )

        self.logo_label.setAlignment(Qt.AlignCenter)
        root.addWidget(self.logo_label)

        title = QLabel("MiSL Measurement Manager")
        title.setAlignment(Qt.AlignCenter)
        title.setStyleSheet("font-size: 18px;")
        root.addWidget(title)

        top_row = QHBoxLayout()
        self.connection_label = QLabel("Connection: Disconnected")
        self.device_status_label = QLabel("Device status: -")
        top_row.addWidget(self.connection_label)
        top_row.addStretch()
        top_row.addWidget(self.device_status_label)
        root.addLayout(top_row)

        value_row = QHBoxLayout()
        self.live_value_label = QLabel("Current live: --.-- mm")
        self.saved_value_label = QLabel("Last saved: --.-- mm")
        value_row.addWidget(self.live_value_label)
        value_row.addStretch()
        value_row.addWidget(self.saved_value_label)
        root.addLayout(value_row)

        controls_row = QHBoxLayout()
        self.connect_button = QPushButton("Connect")
        self.disconnect_button = QPushButton("Disconnect")
        self.disconnect_button.setEnabled(False)

        self.name_input = QLineEdit()
        self.name_input.setPlaceholderText("Име за следващия SAVE запис")

        controls_row.addWidget(self.connect_button)
        controls_row.addWidget(self.disconnect_button)
        controls_row.addWidget(self.name_input)
        root.addLayout(controls_row)

        filter_row = QHBoxLayout()
        self.search_input = QLineEdit()
        self.search_input.setPlaceholderText("Search / filter by name, value or date...")
        self.search_button = QPushButton("Search")
        self.clear_search_button = QPushButton("Clear")
        filter_row.addWidget(self.search_input)
        filter_row.addWidget(self.search_button)
        filter_row.addWidget(self.clear_search_button)
        root.addLayout(filter_row)

        self.table = QTableWidget()
        self.table.setColumnCount(5)
        self.table.setHorizontalHeaderLabels(
            ["ID", "Name", "Value (mm)", "Source", "Created At"]
        )
        self.table.horizontalHeader().setSectionResizeMode(QHeaderView.Stretch)
        self.table.setEditTriggers(QTableWidget.NoEditTriggers)
        self.table.cellDoubleClicked.connect(self._table_cell_double_clicked)
        root.addWidget(self.table, stretch=3)

        action_row = QHBoxLayout()
        self.rename_button = QPushButton("Rename selected")
        self.delete_button = QPushButton("Delete selected")
        self.delete_all_button = QPushButton("Delete all")
        action_row.addWidget(self.rename_button)
        action_row.addWidget(self.delete_button)
        action_row.addWidget(self.delete_all_button)
        root.addLayout(action_row)

        self.log_box = QTextEdit()
        self.log_box.setReadOnly(True)
        self.log_box.setPlaceholderText("App log...")
        root.addWidget(self.log_box, stretch=2)

        self.search_button.clicked.connect(self.refresh_table)
        self.clear_search_button.clicked.connect(self.clear_search)
        self.search_input.returnPressed.connect(self.refresh_table)

        self.rename_button.clicked.connect(self.rename_selected)
        self.delete_button.clicked.connect(self.delete_selected)
        self.delete_all_button.clicked.connect(self.delete_all)

    def set_connected(self, connected: bool):
        self.connection_label.setText(
            "Connection: Connected" if connected else "Connection: Disconnected"
        )
        self.connect_button.setEnabled(not connected)
        self.disconnect_button.setEnabled(connected)

    def set_device_status(self, status: str):
        self.device_status_label.setText(f"Device status: {status}")

    def set_live_value(self, value: float):
        self.live_value_label.setText(f"Current live: {value:.2f} mm")

    def set_last_saved_value(self, value: float):
        self.saved_value_label.setText(f"Last saved: {value:.2f} mm")

    def append_log(self, text: str):
        self.log_box.append(text)

    def handle_save_value(self, value: float):
        name = self.name_input.text().strip()
        display_name = name if name else "Unnamed"

        save_measurement(value=value, name=name, source="BLE")
        self.set_last_saved_value(value)
        self.append_log(f"Saved to DB: {value:.2f} mm, name='{display_name}'")
        self.name_input.clear()
        self.refresh_table()

    def refresh_table(self):
        rows = get_measurements(self.search_input.text().strip())
        self.table.setRowCount(len(rows))

        for row_idx, row_data in enumerate(rows):
            for col_idx, item in enumerate(row_data):
                text = f"{float(item):.2f}" if col_idx == 2 else str(item)
                self.table.setItem(row_idx, col_idx, QTableWidgetItem(text))

    def clear_search(self):
        self.search_input.clear()
        self.refresh_table()

    def _get_selected_row(self):
        row = self.table.currentRow()
        return row if row >= 0 else None

    def _get_selected_measurement_id(self):
        row = self._get_selected_row()
        if row is None:
            return None

        id_item = self.table.item(row, 0)
        return int(id_item.text()) if id_item else None

    def rename_selected(self):
        measurement_id = self._get_selected_measurement_id()
        row = self._get_selected_row()

        if measurement_id is None or row is None:
            QMessageBox.warning(self, "Warning", "Избери ред първо.")
            return

        name_item = self.table.item(row, 1)
        value_item = self.table.item(row, 2)

        current_name = name_item.text() if name_item else ""
        value_text = value_item.text() if value_item else ""

        new_name, ok = QInputDialog.getText(
            self,
            "Rename measurement",
            f"Ново име за {value_text} mm:",
            text=current_name,
        )

        if ok and new_name.strip():
            clean_name = new_name.strip()
            update_measurement_name(measurement_id, clean_name)
            self.refresh_table()
            self.append_log(f"Renamed measurement {measurement_id} -> '{clean_name}'")

    def _table_cell_double_clicked(self, _row: int, column: int):
        if column == 1:
            self.rename_selected()

    def delete_selected(self):
        measurement_id = self._get_selected_measurement_id()
        if measurement_id is None:
            QMessageBox.warning(self, "Warning", "Избери ред първо.")
            return

        reply = QMessageBox.question(
            self,
            "Confirm delete",
            "Сигурен ли си, че искаш да изтриеш избрания запис?"
        )

        if reply == QMessageBox.Yes:
            delete_measurement(measurement_id)
            self.refresh_table()
            self.append_log(f"Deleted measurement {measurement_id}")

    def delete_all(self):
        reply = QMessageBox.question(
            self,
            "Confirm delete all",
            "Сигурен ли си, че искаш да изтриеш всички измервания?"
        )

        if reply == QMessageBox.Yes:
            delete_all_measurements()
            self.refresh_table()
            self.append_log("Deleted all measurements")