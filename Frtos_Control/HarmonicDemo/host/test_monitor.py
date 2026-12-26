"""Linux pseudo-terminal integration test, no board required."""
import csv
import os
import tempfile
from unittest.mock import patch

os.environ["QT_QPA_PLATFORM"] = "offscreen"
from PySide6.QtTest import QTest
from monitor import QApplication, Monitor, QFileDialog

app = QApplication([])
window = Monitor()
window.show()
window.flip()
assert window.rows[-1][-1] == "HIGH"
master, slave = os.openpty()
window.ports.setEditText(os.ttyname(slave))
window.toggle()
assert window.port.isOpen() and not window.rows
QTest.qWait(30)
assert os.read(master, 100) == b"@GET\n"
os.write(master, b"[INFO] CFG CURRENT 10 0 4\n")
QTest.qWait(50)
window.limit.setValue(15)
window.mode.setCurrentIndex(1)
window.rate.setCurrentIndex(1)
window.buttons["SAV"].click()
QTest.qWait(30)
assert os.read(master, 100) == b"@SAV 1512\n"
assert window.trend.limit == 10
os.write(master, b"[INFO] CFG SAVED 15 1 2\n")
QTest.qWait(50)
assert window.trend.limit == 15 and not window.timeout.isActive()
for result, keyword in [("EXTSAVED", "W25Q64"), ("EXTLOAD", "已载入"),
                        ("LOCKED", "未写入"), ("NOFPGA", "未响应"), ("LEGACY", "GD32")]:
    os.write(master, f"[INFO] CFG {result} 15 1 2\n".encode())
    QTest.qWait(50)
    assert keyword in window.feedback.text()
os.write(master, b"Boot\r\n[001000 ms] [INFO ] [demo] SIM RMS=72.")
QTest.qWait(100)
assert not window.rows
os.write(master, b"11 H1=100 H5=20 H5/H1=20.0% HIGH\r\nSIM RMS=70.71 H1=100 H5=0 H5/H1=0.0% OK\n")
QTest.qWait(100)
assert list(window.trend.values) == [20, 0]
assert window.labels[-1].text() == "0.0%"
with tempfile.NamedTemporaryFile() as f:
    with patch.object(QFileDialog, "getSaveFileName", return_value=(f.name, "")):
        window.save()
    with open(f.name, encoding="utf-8-sig") as data:
        assert [row[-1] for row in csv.reader(data)] == ["state", "HIGH", "OK"]
chunks = [f"[INFO] WAVE {i} " + "2710D8F0"*8 + "\r\n" for i in range(8)]
summary = "FPGA RMS=70.71 H1=100 H5=0 H5/H1=0.0% OK\r\n"
os.write(master, ("".join(chunks) + summary).encode())
QTest.qWait(100)
assert window.wave.isVisible() and window.wave.samples == [100, -100]*64
os.write(master, ("".join(chunks[1:]) + summary).encode())
QTest.qWait(100)
assert not window.wave.isVisible()
assert "未上报" in window.flash.text()
for jedec, expected in [("EF4017", "W25Q64"), ("000000", "请核对"), ("FFFFFF", "请核对"), ("AB1234", "AB1234")]:
    message = summary.strip() + " JEDEC=" + jedec + "\r\n"
    os.write(master, ("".join(chunks) + message).encode())
    QTest.qWait(75)
    assert expected in window.flash.text() and window.wave.isVisible()
for bus in ("QSPI", "SPI"):
    message = summary.strip() + " JEDEC=EF4017 BUS=" + bus + "\r\n"
    os.write(master, ("".join(chunks) + message).encode())
    QTest.qWait(75)
    assert window.wave.isVisible() and window.rows[-1][1].endswith(" · " + bus)
    assert bus in window.status.text() and "W25Q64" in window.flash.text()
window.watch.start(40)
QTest.qWait(100)
assert window.labels[0].text() == "—"
window.toggle()
assert window.demo.isActive() and len(window.rows) == 1
os.close(master)
os.close(slave)
window.close()
print("PASS")
