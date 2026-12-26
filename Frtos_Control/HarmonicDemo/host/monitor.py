"""LogicPi G1 harmonic telemetry, 115200 8N1."""
import csv
import re
import sys
import struct
from collections import deque
from datetime import datetime

from PySide6.QtCore import QIODevice, QPointF, Qt, QTimer
from PySide6.QtGui import QColor, QPainter, QPen
from PySide6.QtSerialPort import QSerialPort, QSerialPortInfo
from PySide6.QtWidgets import (
    QApplication, QComboBox, QFileDialog, QFrame, QHBoxLayout, QLabel,
    QMessageBox, QPlainTextEdit, QPushButton, QSpinBox, QVBoxLayout, QWidget,
)

FRAME = re.compile(
    r"\b(SIM|FPGA) RMS=(\d+\.\d+) H1=(\d+) H5=(\d+) H5/H1=(\d+\.\d+)% (OK|HIGH)(?: JEDEC=([0-9A-F]{6}))?(?: BUS=(QSPI|SPI))?$"
)
MINT = "#54e2bb"
CORAL = "#ff927e"


WAVE = re.compile(r"\bWAVE ([0-7]) ([0-9A-F]{64})$")


class Waveform(QWidget):
    samples = ()

    def paintEvent(self, event):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        width, height = self.width()-55, self.height()-54
        p.setPen(QColor("#aec4db"))
        p.drawText(0, 15, "FPGA  ·  单周期采样  /  128 点")
        p.drawText(43, self.height()-6, "0 ms")
        p.drawText(width, self.height()-6, "20 ms")
        for value in (-100, 0, 100):
            y = 26 + height * (0.5 - value/260)
            p.setPen(QColor("#93a8bf"))
            p.drawText(QPointF(0, y+5), str(value))
            p.setPen(QColor("#304055"))
            p.drawLine(QPointF(43, y), QPointF(width+43, y))
        p.setPen(QPen(QColor("#73caff"), 2))
        for i, sample in enumerate(self.samples):
            point = QPointF(43 + width*i/128, 26 + height*(0.5-sample/260))
            if i:
                p.drawLine(previous, point)
            previous = point
        p.end()


class Trend(QWidget):
    limit = 10
    def __init__(self):
        super().__init__()
        self.values = deque(maxlen=60)
        self.setMinimumHeight(170)

    def paintEvent(self, event):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        w, h = self.width() - 68, self.height() - 42
        scale = max(30, max(self.values, default=0))
        def y(v):
            return 14 + h * (1 - v / scale)
        for v in sorted({0, self.limit, 20, scale}):
            alarm = v == self.limit
            p.setPen(QColor(CORAL if alarm else "#93a8bf"))
            p.drawText(QPointF(0, y(v)+5), f"{v:g}%")
            p.setPen(QPen(QColor("#995948" if alarm else "#304055"), 1,
                          Qt.PenStyle.DashLine if alarm else Qt.PenStyle.SolidLine))
            p.drawLine(QPointF(52, y(v)), QPointF(w+52, y(v)))
        p.setPen(QColor("#93a8bf"))
        p.drawText(52, h+37, "最多 60 帧")
        p.drawText(w+18, h+37, "最新")
        last = None
        for i, v in enumerate(self.values):
            pt = QPointF(52 + w * (60-len(self.values)+i)/59, y(v))
            p.setPen(QPen(QColor(CORAL if v >= self.limit else MINT), 2))
            if last is not None:
                p.drawLine(last, pt)
            p.drawEllipse(pt, 2, 2)
            last = pt
        p.end()


class Monitor(QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("LogicPi G1 · 谐波监测")
        self.resize(930, 690)
        self.setStyleSheet("""
            QWidget {background:#0c1420;color:#edf5ff;font-size:14px}
            QFrame#card,QPlainTextEdit,QComboBox,QPushButton {background:#152234;
                border:1px solid #293c51;border-radius:8px;padding:8px}
            QLabel,Trend {background:transparent}
            QPushButton:hover {border-color:#54e2bb}
            QPushButton:disabled {color:#637790}
            QPushButton#primary {background:#54e2bb;color:#09211e;font-weight:bold}
            QPlainTextEdit {font-family:monospace;color:#aec4db;font-size:13px}
        """)
        self.port = QSerialPort(self)
        self.port.setBaudRate(115200)
        self.port.readyRead.connect(self.receive)
        self.port.errorOccurred.connect(self.error)
        self.buffer = bytearray()
        self.rows = deque(maxlen=10000)
        self.demo = QTimer(self, interval=1000)
        self.demo.timeout.connect(self.generate)
        self.watch = QTimer(self, interval=3500, singleShot=True)
        self.watch.timeout.connect(self.stale)
        root = QVBoxLayout(self)
        root.setContentsMargins(24, 22, 24, 22)
        root.setSpacing(14)

        def row():
            layout = QHBoxLayout()
            root.addLayout(layout)
            return layout

        top = row()
        title = QLabel("LogicPi G1   /   谐波监测")
        title.setStyleSheet("font-size:23px;font-weight:bold")
        top.addWidget(title)
        top.addStretch()
        self.flash = QLabel()
        top.addWidget(self.flash)
        top.addSpacing(12)
        self.status = QLabel()
        top.addWidget(self.status)
        controls = row()
        self.ports = QComboBox()
        controls.addWidget(self.ports, 1)
        self.refresh = QPushButton("刷新")
        self.refresh.clicked.connect(self.scan)
        controls.addWidget(self.refresh)
        controls.addWidget(QLabel("115200 · 8N1   "))
        self.link = QPushButton("连接串口")
        self.link.setObjectName("primary")
        self.link.clicked.connect(self.toggle)
        controls.addWidget(self.link)
        self.inject = QPushButton("注入 20% 五次谐波")
        self.inject.clicked.connect(self.flip)
        controls.addWidget(self.inject)
        self.config = QWidget()
        settings = QHBoxLayout(self.config)
        settings.setContentsMargins(0, 0, 0, 0)
        self.limit = QSpinBox()
        self.limit.setRange(1, 30)
        self.limit.setSuffix("%")
        self.mode = QComboBox()
        self.mode.addItems(["纯正弦", "五次 20%"])
        self.rate = QComboBox()
        self.rate.addItems(["1 Hz", "2 Hz", "4 Hz"])
        for title, control in [("报警", self.limit), ("波形", self.mode), ("上报", self.rate)]:
            settings.addWidget(QLabel(title))
            settings.addWidget(control)
        settings.addStretch()
        self.buttons = {}
        for cmd, title in [("GET", "读当前"), ("SET", "临时应用"),
                           ("SAV", "保存到板卡"), ("LOAD", "载入已存")]:
            button = QPushButton(title)
            button.clicked.connect(lambda checked=False, c=cmd: self.request(c))
            self.buttons[cmd] = button
            settings.addWidget(button)
        root.addWidget(self.config)
        self.feedback = QLabel()
        root.addWidget(self.feedback)
        self.timeout = QTimer(self, interval=2000, singleShot=True)
        self.timeout.timeout.connect(self.no_reply)
        cards = row()
        self.labels = []
        for name in ("有效值   RMS", "基波峰值   H1", "五次峰值   H5", "五次含量   H5 / H1"):
            card = QFrame(objectName="card")
            layout = QVBoxLayout(card)
            hint = QLabel(name)
            hint.setStyleSheet("color:#a3b8ce")
            layout.addWidget(hint)
            value = QLabel("—")
            layout.addWidget(value)
            self.labels.append(value)
            cards.addWidget(card, 1)
        chart = QFrame(objectName="card")
        layout = QVBoxLayout(chart)
        self.caption = QLabel()
        layout.addWidget(self.caption)
        self.trend = Trend()
        layout.addWidget(self.trend)
        charts = QHBoxLayout()
        charts.addWidget(chart, 1)
        self.wave = Waveform()
        charts.addWidget(self.wave, 1)
        root.addLayout(charts, 1)
        foot = row()
        foot.addWidget(QLabel("接收日志    /    本机时间"))
        foot.addStretch()
        export = QPushButton("导出 CSV")
        export.clicked.connect(self.save)
        foot.addWidget(export)
        self.log = QPlainTextEdit(readOnly=True)
        self.log.setMaximumBlockCount(300)
        self.log.setFixedHeight(128)
        root.addWidget(self.log)
        self.scan()
        self.offline()

    def request(self, cmd):
        if not self.port.isOpen() or self.timeout.isActive():
            return
        payload = "@" + cmd
        if cmd in ("SET", "SAV"):
            payload += f" {self.limit.value():02d}{self.mode.currentIndex()}{1 << self.rate.currentIndex()}"
        data = (payload + "\n").encode("ascii")
        if self.port.write(data) != len(data):
            self.no_reply()
            return
        self.feedback.setText("等待板卡确认…")
        self.config.setEnabled(False)
        self.timeout.start()

    def no_reply(self):
        self.config.setEnabled(True)
        self.feedback.setText("参数未确认，请检查新版 ARM 固件和 PA10 接收线路，再点「读当前」。")

    def set_limit(self, value):
        self.trend.limit = value
        self.caption.setText(f"五次含量趋势     ·     当前阈值 {value}%")
        self.trend.update()

    def config_reply(self, match):
        result, limit, mode, rate = match.groups()
        if not 1 <= int(limit) <= 30:
            return
        if result != "KEY":
            self.timeout.stop()
            self.config.setEnabled(True)
        self.set_limit(int(limit))
        if result != "KEY":
            self.limit.setValue(int(limit))
            self.rate.setCurrentText(rate + " Hz")
        self.mode.setCurrentIndex(int(mode))
        messages = {"CURRENT": "已读取运行参数", "LOADED": "已载入 Flash 参数",
                    "DEFAULT": "无有效存档，使用默认参数", "APPLIED": "已临时应用，断电不保留",
                    "KEY": "按键已切换波形，未保存", "SAVED": "已保存到板卡内部 Flash",
                    "EXTLOAD": "已载入 W25Q64 参数",
                    "EXTSAVED": "已保存到 W25Q64，FPGA 回读校验通过",
                    "LOCKED": "参数区受保护，未写入。请检查扇区内容",
                    "NOFPGA": "参数接口未响应，请确认 FPGA 已加载支持参数读写的版本",
                    "LEGACY": "外部无存档，已读取 GD32 内部参数。点保存可迁移到 W25Q64",
                    "ERROR": "操作失败，已回读当前参数"}
        self.feedback.setText(messages[result])

    def scan(self):
        self.ports.clear()
        for info in QSerialPortInfo.availablePorts():
            self.ports.addItem(info.systemLocation() + "  " + info.description(),
                               info.systemLocation())
        self.ports.setEditable(True)
        if not self.ports.count():
            self.ports.setEditText("/dev/ttyACM0")

    def reset_session(self):
        self.timeout.stop()
        self.config.setEnabled(True)
        self.config.setVisible(self.port.isOpen())
        self.feedback.setVisible(self.port.isOpen())
        self.feedback.clear()
        self.limit.setValue(10)
        self.rate.setCurrentIndex(2)
        self.mode.setCurrentIndex(0)
        self.set_limit(10)
        self.buffer.clear()
        self.parts = []
        self.flash.clear()
        self.wave.hide()
        self.rows.clear()
        self.log.clear()
        self.trend.values.clear()
        self.trend.update()
        for label in self.labels:
            label.setText("—")

    def state(self, text, color=MINT):
        self.status.setText(text)
        self.status.setStyleSheet(f"color:{color};font-weight:bold")

    def offline(self, message=""):
        self.watch.stop()
        self.port.close()
        self.reset_session()
        self.ports.setEnabled(True)
        self.refresh.setEnabled(True)
        self.inject.setEnabled(True)
        self.link.setText("连接串口")
        self.high = False
        self.inject.setText("注入 20% 五次谐波")
        self.demo.start()
        self.generate()
        if message:
            QMessageBox.warning(self, "串口已断开，返回离线演示", message)

    def toggle(self):
        if self.port.isOpen():
            self.offline()
            return
        path = self.ports.currentText().split()
        if not path:
            return
        self.port.setPortName(path[0])
        if not self.port.open(QIODevice.OpenModeFlag.ReadWrite):
            QMessageBox.warning(self, "连接失败", self.port.errorString())
            return
        self.demo.stop()
        self.reset_session()
        self.inject.setEnabled(False)
        self.refresh.setEnabled(False)
        self.ports.setEnabled(False)
        self.link.setText("断开串口")
        self.state("串口已连接 · 等待数据")
        self.watch.start()
        self.request("GET")

    def error(self, code):
        if self.port.isOpen() and code in (QSerialPort.SerialPortError.ResourceError,
                                           QSerialPort.SerialPortError.ReadError):
            message = self.port.errorString()
            QTimer.singleShot(0, lambda: self.offline(message))

    def stale(self):
        self.flash.clear()
        self.wave.hide()
        self.parts.clear()
        self.state("串口 · 数据超时，请检查固件", CORAL)
        for label in self.labels:
            label.setText("—")

    def flip(self):
        self.high = not self.high
        self.inject.setText("恢复纯正弦" if self.high else "注入 20% 五次谐波")
        self.generate()

    def generate(self):
        if self.high:
            self.line("SIM RMS=72.11 H1=100 H5=20 H5/H1=20.0% HIGH")
        else:
            self.line("SIM RMS=70.71 H1=100 H5=0 H5/H1=0.0% OK")

    def receive(self):
        self.buffer.extend(bytes(self.port.readAll()))
        while b"\n" in self.buffer:
            raw, _, self.buffer = self.buffer.partition(b"\n")
            self.line(raw.decode("utf-8", "replace").strip())
        if len(self.buffer) > 4096:
            self.buffer.clear()

    def line(self, text):
        now = datetime.now().isoformat(timespec="milliseconds")
        chunk = WAVE.search(text)
        if chunk:
            number = int(chunk[1])
            if number == 0:
                self.parts.clear()
            if number == len(self.parts):
                self.parts.append(bytes.fromhex(chunk[2]))
            else:
                self.parts.clear()
            return
        self.log.appendPlainText(now[11:] + "  " + text)
        cfg = re.search(r"\bCFG (CURRENT|LOADED|DEFAULT|APPLIED|SAVED|KEY|ERROR|EXTLOAD|EXTSAVED|LOCKED|NOFPGA|LEGACY) (\d{2}) ([01]) ([124])$", text)
        if cfg:
            self.config_reply(cfg)
            return
        match = FRAME.search(text)
        if not match:
            return
        kind, rms, h1, h5, ratio, status, jedec, bus = match.groups()
        if kind == "FPGA":
            if not jedec:
                description, ink = "Flash ID 未上报", "#aec4db"
            elif jedec == "EF4017":
                description, ink = "W25Q64 · EF 40 17", MINT
            else:
                description, ink = f"Flash ID {jedec} · 请核对", CORAL
            self.flash.setText(description)
            self.flash.setStyleSheet(f"color:{ink}")
        else:
            self.flash.clear()
        complete = kind == "FPGA" and len(self.parts) == 8
        if complete:
            raw = struct.unpack(">128h", b"".join(self.parts))
            self.wave.samples = [value / 100 for value in raw]
            self.wave.update()
        self.wave.setVisible(complete)
        self.parts.clear()
        if self.port.isOpen():
            self.watch.start()
            source = "串口 · FPGA" if kind == "FPGA" else "串口 · 板端模拟"
            if kind == "FPGA" and bus:
                source += " · " + bus
        else:
            source = "离线演示"
        self.rows.append((now, source, rms, h1, h5, ratio, status))
        high = status == "HIGH"
        color = CORAL if high else MINT
        self.state(source + ("   ● 超限" if high else "   ● 正常"), color)
        for i, (label, value) in enumerate(zip(self.labels, (rms, h1, h5, ratio+"%"))):
            label.setText(value)
            ink = color if i == 3 else "#edf5ff"
            label.setStyleSheet(f"font-size:29px;font-weight:bold;color:{ink}")
        self.trend.values.append(float(ratio))
        self.trend.update()

    def save(self):
        name, _ = QFileDialog.getSaveFileName(self, "导出当前会话", "harmonics.csv", "CSV (*.csv)")
        if name:
            try:
                with open(name, "w", newline="", encoding="utf-8-sig") as file:
                    writer = csv.writer(file)
                    writer.writerow(["time", "source", "RMS", "H1", "H5", "H5_percent", "state"])
                    writer.writerows(self.rows)
            except OSError as exc:
                QMessageBox.warning(self, "导出失败", str(exc))


if __name__ == "__main__":
    app = QApplication(sys.argv)
    window = Monitor()
    window.show()
    sys.exit(app.exec())
