Intelligent Measurement Glove
-----------
Description

This project presents an intelligent measurement glove for determining the distance between two fingers using a Hall Effect sensor and a permanent magnet. The system is based on the Seeed Studio XIAO ESP32-C6 microcontroller and communicates wirelessly with a desktop application through Bluetooth Low Energy (BLE).

The glove measures the distance between the fingers, processes the sensor data, displays the result on an OLED display, and sends the measurements to a desktop application for storage and analysis.

Hardware Components
Seeed Studio XIAO ESP32-C6
A1324 Hall Effect Sensor
Neodymium Magnet Ø10 × 2 mm
SSD1306 OLED Display (128 × 64)
Li-Po Battery
Software Components
Embedded Software
Arduino IDE
C++
Bluetooth Low Energy (BLE)
Desktop Application
Python
PySide6 (Qt Framework)
Bleak
SQLite
Main Features
Real-time distance measurement
OLED display visualization
Bluetooth Low Energy communication
Automatic measurement saving
Local SQLite database storage
Measurement search and management
Low power operation mode
System Operation
The Hall Effect sensor detects changes in the magnetic field.
The ESP32-C6 processes the analog signal.
The measured distance is calculated using a calibration table.
Results are displayed on the OLED display.
Stable measurements are transmitted via BLE.
The desktop application receives and stores the data.
.
Calibration

The measurement system is calibrated using reference thickness samples. Raw sensor values are converted into millimeter values through a calibration table with a resolution of 0.1 mm.
