#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

"""Deterministic Wayland client for adaptive-cursor visual validation.

The client never edits KWin settings or injects pointer input. It provides
asymmetric geometry, exact color patches, native client cursor-shape changes,
and JSONL event/cadence evidence for manual physical or private nested tests.
"""

import argparse
from datetime import datetime, timezone
import functools
import json
import math
from pathlib import Path
import sys
import time

from PySide6.QtCore import QPointF, QRect, QRectF, QTimer, Qt
from PySide6.QtGui import (
    QBrush,
    QColor,
    QFont,
    QImage,
    QKeyEvent,
    QLinearGradient,
    QPainter,
    QPen,
    QPolygonF,
)
from PySide6.QtWidgets import QApplication, QWidget


PAGE_ORDER = ("quadrants", "grid", "stripes", "gradients", "shapes", "path")
GRAY_SWATCHES = (0, 32, 64, 96, 112, 120, 127, 128, 135, 144, 160, 192, 224, 255)
STRIPE_PERIODS = (1, 2, 3, 5, 8, 13)

SHAPES = (
    ("arrow", "Arrow", Qt.CursorShape.ArrowCursor),
    ("ibeam", "I-beam", Qt.CursorShape.IBeamCursor),
    ("resize-h", "Horizontal resize", Qt.CursorShape.SizeHorCursor),
    ("resize-v", "Vertical resize", Qt.CursorShape.SizeVerCursor),
    ("resize-fdiag", "Diagonal / resize", Qt.CursorShape.SizeFDiagCursor),
    ("resize-bdiag", "Diagonal \\ resize", Qt.CursorShape.SizeBDiagCursor),
    ("crosshair", "Crosshair", Qt.CursorShape.CrossCursor),
    ("busy", "Busy", Qt.CursorShape.BusyCursor),
    ("hand", "Pointing hand", Qt.CursorShape.PointingHandCursor),
    ("forbidden", "Forbidden", Qt.CursorShape.ForbiddenCursor),
)
SHAPE_BY_NAME = {name: shape for name, _label, shape in SHAPES}
LEGACY_SHAPE_ALIASES = {
    "arrow": "arrow",
    "ibeam": "ibeam",
    "resize": "resize-h",
    "crosshair": "crosshair",
    "busy": "busy",
    "hand": "hand",
}


def quadrant_split(width, height):
    return int(width * 0.43), int(height * 0.57)


def grid_cell_at(x, y, width, height):
    column = min(6, max(0, int(x * 7 / max(1, width))))
    row = min(4, max(0, int(y * 5 / max(1, height))))
    return row, column


def shape_tile_at(x, y, width, height):
    column = min(4, max(0, int(x * 5 / max(1, width))))
    row = min(1, max(0, int(y * 2 / max(1, height))))
    return row * 5 + column


def stripe_bit(x, y, period, orientation):
    if orientation == "vertical":
        coordinate = x
    elif orientation == "horizontal":
        coordinate = y
    else:
        coordinate = x + y
    return (int(coordinate) // period) % 2


@functools.lru_cache(maxsize=64)
def _stripe_tile(period, orientation, first_rgba, second_rgba):
    """Build and cache a deterministic stripe tile image."""
    size = period * 2
    first = QColor.fromRgba(first_rgba)
    second = QColor.fromRgba(second_rgba)
    image = QImage(size, size, QImage.Format.Format_ARGB32_Premultiplied)
    for y in range(size):
        for x in range(size):
            image.setPixelColor(x, y, second if stripe_bit(x, y, period, orientation) else first)
    return image


def stripe_brush(period, orientation, first, second):
    """Create a cached deterministic hard-edged brush for stripe fills."""
    return QBrush(_stripe_tile(period, orientation, first.rgba(), second.rgba()))


def checkpoint_path(width, height):
    """Return 24 asymmetric logical checkpoints, inset from all edges."""
    right = max(2.0, width - 3.0)
    bottom = max(2.0, height - 3.0)
    return (
        QPointF(2, 2), QPointF(width * 0.5, 2), QPointF(right, 2),
        QPointF(right, height * 0.5), QPointF(right, bottom),
        QPointF(width * 0.5, bottom), QPointF(2, bottom), QPointF(2, height * 0.5),
        QPointF(8, 8), QPointF(width * 0.37, 8), QPointF(width - 9, 8),
        QPointF(width - 9, height * 0.63), QPointF(width - 9, height - 9),
        QPointF(width * 0.61, height - 9), QPointF(8, height - 9),
        QPointF(8, height * 0.41), QPointF(32, 32), QPointF(width - 33, 32),
        QPointF(width - 33, height - 33), QPointF(32, height - 33),
        QPointF(width * 0.43, height * 0.57), QPointF(width * 0.71, height * 0.29),
        QPointF(width * 0.19, height * 0.73), QPointF(width * 0.5, height * 0.5),
    )


class JsonLogger:
    def __init__(self, destination):
        self.stream = None
        self.owns_stream = False
        if destination == "-":
            self.stream = sys.stdout
        elif destination:
            path = Path(destination).expanduser()
            path.parent.mkdir(parents=True, exist_ok=True)
            self.stream = path.open("w", encoding="utf-8")
            self.owns_stream = True

    def emit(self, event, **fields):
        if self.stream is None:
            return
        record = {
            "event": event,
            "monotonic_ns": time.monotonic_ns(),
            "wall_time": datetime.now(timezone.utc).isoformat(),
        }
        record.update(fields)
        print(json.dumps(record, sort_keys=True, separators=(",", ":")),
              file=self.stream, flush=True)

    def close(self):
        if self.owns_stream and self.stream is not None:
            self.stream.close()


class TestCanvas(QWidget):
    def __init__(self, args, logger=None):
        super().__init__()
        self.args = args
        self.logger = logger or JsonLogger(None)
        self.setWindowTitle("Adaptive Cursor deterministic visual test")
        self.resize(1280, 800)
        self.setMouseTracking(True)

        self.auto_pages = args.page == "all"
        self.page_index = 0 if self.auto_pages else PAGE_ORDER.index(args.page)
        self.dwell = max(0.25, float(args.dwell))
        self.animate = bool(args.animate)
        self.paused = False
        self.animation_started_ns = time.monotonic_ns()
        self.pause_started_ns = 0
        self.paused_total_ns = 0
        self.last_tick_ns = None
        self.last_paint_ns = None
        self.last_motion_log_ns = 0
        self.last_shape_name = None
        self._connected_window_handle = None
        self.default_shape_name = LEGACY_SHAPE_ALIASES[args.shape]
        self.set_shape(self.default_shape_name, "startup")

        self.timer = QTimer(self)
        self.timer.setTimerType(Qt.TimerType.PreciseTimer)
        self.timer.setInterval(16)
        self.timer.timeout.connect(self.tick)
        if self.animate or self.auto_pages:
            self.timer.start()

        if args.seconds > 0:
            QTimer.singleShot(round(args.seconds * 1000), QApplication.instance().quit)

    @property
    def page(self):
        return PAGE_ORDER[self.page_index]

    def animation_elapsed_ns(self):
        now = self.pause_started_ns if self.paused else time.monotonic_ns()
        return max(0, now - self.animation_started_ns - self.paused_total_ns)

    def animation_phase(self):
        return (self.animation_elapsed_ns() / 1_000_000_000.0) % 1.0

    def context(self):
        screen = self.screen()
        position = self.mapFromGlobal(self.cursor().pos())
        return {
            "output": screen.name() if screen else None,
            "page": self.page,
            "expected_mode": self.args.expected_mode,
            "cursor_shape": self.last_shape_name,
            "pointer_x": round(position.x(), 3),
            "pointer_y": round(position.y(), 3),
            "dpr": round(self.devicePixelRatioF(), 4),
            "window_width": self.width(),
            "window_height": self.height(),
            "animation_phase": round(self.animation_phase(), 6),
        }

    def log(self, event, **fields):
        context = self.context()
        context.update(fields)
        self.logger.emit(event, **context)

    def log_screen(self, event="screen"):
        screen = self.screen()
        if not screen:
            return
        geometry = screen.geometry()
        available = screen.availableGeometry()
        self.log(
            event,
            geometry=[geometry.x(), geometry.y(), geometry.width(), geometry.height()],
            available_geometry=[available.x(), available.y(), available.width(), available.height()],
            refresh_hz=round(screen.refreshRate(), 3),
            orientation=screen.orientation().name,
            logical_dpi=[round(screen.logicalDotsPerInchX(), 3), round(screen.logicalDotsPerInchY(), 3)],
            physical_dpi=[round(screen.physicalDotsPerInchX(), 3), round(screen.physicalDotsPerInchY(), 3)],
        )

    def showEvent(self, event):
        super().showEvent(event)
        handle = self.windowHandle()
        if handle is not None and handle is not self._connected_window_handle:
            if self._connected_window_handle is not None:
                try:
                    self._connected_window_handle.screenChanged.disconnect(self.screen_changed)
                except (RuntimeError, TypeError):
                    pass
            handle.screenChanged.connect(self.screen_changed)
            self._connected_window_handle = handle
        QTimer.singleShot(0, lambda: self.log_screen("start"))

    def screen_changed(self, _screen):
        self.log_screen("screen_changed")

    def set_shape(self, name, reason="manual"):
        if name not in SHAPE_BY_NAME:
            name = "arrow"
        if name == self.last_shape_name:
            return
        self.last_shape_name = name
        self.setCursor(SHAPE_BY_NAME[name])
        if self.isVisible():
            self.log("cursor_shape", reason=reason)

    def set_page(self, index, reason="manual"):
        self.auto_pages = False
        self.page_index = index % len(PAGE_ORDER)
        if self.page != "shapes":
            self.set_shape(self.default_shape_name, "page_change")
        self.log("page_change", reason=reason)
        self.update()

    def tick(self):
        now = time.monotonic_ns()
        if self.last_tick_ns is not None:
            interval_ms = (now - self.last_tick_ns) / 1_000_000.0
            self.log("timer_tick", interval_ms=round(interval_ms, 4),
                     deadline_error_ms=round(interval_ms - 16.0, 4))
        self.last_tick_ns = now
        if self.auto_pages:
            new_index = int(self.animation_elapsed_ns() / 1_000_000_000.0 / self.dwell) % len(PAGE_ORDER)
            if new_index != self.page_index:
                self.page_index = new_index
                self.log("page_change", reason="dwell")
        self.update()

    def toggle_pause(self):
        now = time.monotonic_ns()
        if self.paused:
            self.paused_total_ns += now - self.pause_started_ns
            self.paused = False
            if self.animate or self.auto_pages:
                self.timer.start()
        else:
            self.pause_started_ns = now
            self.paused = True
            self.timer.stop()
        self.log("pause", paused=self.paused)

    def reset_animation(self):
        self.animation_started_ns = time.monotonic_ns()
        self.paused_total_ns = 0
        if self.paused:
            self.pause_started_ns = self.animation_started_ns
        self.log("animation_reset")
        self.update()

    def keyPressEvent(self, event: QKeyEvent):
        legacy = {
            Qt.Key.Key_1: "arrow",
            Qt.Key.Key_2: "ibeam",
            Qt.Key.Key_3: "resize-h",
            Qt.Key.Key_4: "crosshair",
            Qt.Key.Key_5: "busy",
            Qt.Key.Key_6: "hand",
        }
        function_keys = {
            getattr(Qt.Key, f"Key_F{i + 1}"): shape[0]
            for i, shape in enumerate(SHAPES)
        }
        page_keys = {
            Qt.Key.Key_Q: "quadrants",
            Qt.Key.Key_G: "grid",
            Qt.Key.Key_S: "stripes",
            Qt.Key.Key_D: "gradients",
            Qt.Key.Key_C: "shapes",
            Qt.Key.Key_P: "path",
        }
        key = event.key()
        if key in legacy:
            self.default_shape_name = legacy[key]
            self.set_shape(legacy[key], "number_key")
        elif key in function_keys:
            self.default_shape_name = function_keys[key]
            self.set_shape(function_keys[key], "function_key")
        elif key in page_keys:
            self.set_page(PAGE_ORDER.index(page_keys[key]), "page_key")
        elif key == Qt.Key.Key_PageDown:
            self.set_page(self.page_index + 1, "page_down")
        elif key == Qt.Key.Key_PageUp:
            self.set_page(self.page_index - 1, "page_up")
        elif key == Qt.Key.Key_Space:
            self.toggle_pause()
        elif key == Qt.Key.Key_R:
            self.reset_animation()
        elif key == Qt.Key.Key_A:
            self.animate = not self.animate
            if self.animate and not self.paused:
                self.timer.start()
            elif not self.auto_pages:
                self.timer.stop()
            self.log("animate", enabled=self.animate)
        elif key == Qt.Key.Key_Escape:
            self.log("exit", reason="escape")
            QApplication.instance().quit()
        else:
            super().keyPressEvent(event)

    def mouseMoveEvent(self, event):
        position = event.position()
        if self.page == "shapes":
            index = shape_tile_at(position.x(), position.y(), self.width(), self.height())
            self.set_shape(SHAPES[index][0], "hover_tile")
        now = time.monotonic_ns()
        if now - self.last_motion_log_ns >= 50_000_000:  # 20 Hz maximum
            self.last_motion_log_ns = now
            self.log("motion", local_x=round(position.x(), 3), local_y=round(position.y(), 3))
        super().mouseMoveEvent(event)

    def paintEvent(self, _event):
        now = time.monotonic_ns()
        interval_ms = None if self.last_paint_ns is None else (now - self.last_paint_ns) / 1_000_000.0
        self.last_paint_ns = now
        painter = QPainter(self)
        self.paint_page(painter, self.width(), self.height(), self.page, self.animation_phase())
        painter.end()
        self.log("paint", paint_interval_ms=None if interval_ms is None else round(interval_ms, 4))

    @staticmethod
    def paint_page(painter, width, height, page, phase=0.0):
        painter.setRenderHint(QPainter.RenderHint.Antialiasing, False)
        painter.fillRect(0, 0, width, height, QColor("#202020"))
        if page == "quadrants":
            TestCanvas.paint_quadrants(painter, width, height)
        elif page == "grid":
            TestCanvas.paint_grid(painter, width, height)
        elif page == "stripes":
            TestCanvas.paint_stripes(painter, width, height)
        elif page == "gradients":
            TestCanvas.paint_gradients(painter, width, height, phase)
        elif page == "shapes":
            TestCanvas.paint_shapes(painter, width, height)
        elif page == "path":
            TestCanvas.paint_path(painter, width, height, phase)

    @staticmethod
    def label(painter, rect, text, color=QColor("white"), size=14, alignment=None):
        painter.setPen(color)
        painter.setFont(QFont("sans", size, QFont.Weight.Bold))
        alignment = alignment or Qt.AlignmentFlag.AlignCenter
        painter.drawText(QRectF(rect), alignment, text)

    @staticmethod
    def corner_l(painter, rect, corner, color):
        painter.setPen(QPen(color, 5))
        inset, length = 9, min(46, max(15, min(rect.width(), rect.height()) // 4))
        if corner == "tl":
            x, y, dx, dy = rect.left() + inset, rect.top() + inset, 1, 1
        elif corner == "tr":
            x, y, dx, dy = rect.right() - inset, rect.top() + inset, -1, 1
        elif corner == "bl":
            x, y, dx, dy = rect.left() + inset, rect.bottom() - inset, 1, -1
        else:
            x, y, dx, dy = rect.right() - inset, rect.bottom() - inset, -1, -1
        painter.drawLine(x, y, x + dx * length, y)
        painter.drawLine(x, y, x, y + dy * length)

    @staticmethod
    def paint_quadrants(painter, width, height):
        split_x, split_y = quadrant_split(width, height)
        gap = 3
        rects = (
            QRect(0, 0, max(1, split_x - gap), max(1, split_y - gap)),
            QRect(split_x + gap, 0, max(1, width - split_x - gap), max(1, split_y - gap)),
            QRect(0, split_y + gap, max(1, split_x - gap), max(1, height - split_y - gap)),
            QRect(split_x + gap, split_y + gap, max(1, width - split_x - gap), max(1, height - split_y - gap)),
        )
        # Q1 checkerboard.
        q1 = rects[0]
        for y in range(q1.top(), q1.bottom() + 1, 8):
            for x in range(q1.left(), q1.right() + 1, 8):
                color = QColor(28, 36, 55) if ((x // 8) + (y // 8)) % 2 else QColor(224, 232, 245)
                painter.fillRect(x, y, 8, 8, color)
        # Q2 left-to-right grayscale.
        gradient = QLinearGradient(rects[1].left(), 0, rects[1].right(), 0)
        gradient.setColorAt(0.0, QColor(20, 20, 20))
        gradient.setColorAt(1.0, QColor(245, 245, 245))
        painter.fillRect(rects[1], gradient)
        # Q3 prime-width vertical RGB/CMY bands.
        colors = ("#ff0000", "#00ffff", "#00ff00", "#ff00ff", "#0000ff", "#ffff00")
        for index, x in enumerate(range(rects[2].left(), rects[2].right() + 1, 13)):
            painter.fillRect(x, rects[2].top(), 13, rects[2].height(), QColor(colors[index % len(colors)]))
        # Q4 concentric rectangles.
        painter.fillRect(rects[3], QColor("#e4d9bd"))
        for inset in range(5, max(6, min(rects[3].width(), rects[3].height()) // 2), 13):
            painter.setPen(QPen(QColor("#263554") if (inset // 13) % 2 else QColor("#c03562"), 4))
            painter.drawRect(rects[3].adjusted(inset, inset, -inset, -inset))

        painter.fillRect(split_x - gap, 0, gap * 2, height, QColor(117, 117, 117))
        painter.fillRect(0, split_y - gap, width, gap * 2, QColor(117, 117, 117))
        labels = ("Q1 TL\n8 px checker", "Q2 TR\nL → R grayscale",
                  "Q3 BL\n13 px vertical bands", "Q4 BR\nconcentric rings")
        corners = ("tl", "tr", "bl", "br")
        for rect, text, corner in zip(rects, labels, corners):
            TestCanvas.label(painter, rect.adjusted(55, 55, -55, -55), text,
                             QColor("white") if corner != "br" else QColor("#101820"), 17)
            TestCanvas.corner_l(painter, rect, corner, QColor("#ff8c00"))
            painter.setPen(QPen(QColor("black"), 1))
            painter.drawRect(rect.adjusted(0, 0, -1, -1))
            painter.setPen(QPen(QColor("white"), 4))
            painter.drawRect(rect.adjusted(3, 3, -4, -4))

    @staticmethod
    def paint_grid(painter, width, height):
        for row in range(5):
            y0, y1 = row * height // 5, (row + 1) * height // 5
            for column in range(7):
                x0, x1 = column * width // 7, (column + 1) * width // 7
                rect = QRect(x0, y0, max(1, x1 - x0), max(1, y1 - y0))
                dark = (row + column) % 2 == 0
                painter.fillRect(rect, QColor(38, 44, 58) if dark else QColor(222, 226, 214))
                foreground = QColor("white") if dark else QColor("#101010")
                painter.setPen(QPen(foreground, 1))
                painter.drawRect(rect.adjusted(0, 0, -1, -1))
                center = rect.center()
                painter.drawLine(center.x() - 10, center.y(), center.x() + 10, center.y())
                painter.drawLine(center.x(), center.y() - 10, center.x(), center.y() + 10)
                painter.drawLine(center.x() - 18, center.y() + 18, center.x() + 14, center.y() - 14)
                painter.drawLine(center.x() + 14, center.y() - 14, center.x() + 7, center.y() - 12)
                painter.drawLine(center.x() + 14, center.y() - 14, center.x() + 12, center.y() - 7)
                for inset in (2, 8, 32):
                    if inset * 2 < min(rect.width(), rect.height()):
                        painter.drawPoint(rect.left() + inset, rect.top() + inset)
                        painter.drawPoint(rect.right() - inset, rect.bottom() - inset)
                TestCanvas.label(painter, rect, f"R{row + 1:02d}C{column + 1:02d}", foreground, 11)
        painter.fillRect(0, 0, min(width, 470), 24, QColor(0, 0, 0, 205))
        painter.setPen(QColor("white"))
        painter.setFont(QFont("monospace", 9))
        painter.drawText(6, 17, f"origin=(0,0) logical={width}x{height}  7 columns × 5 rows")

    @staticmethod
    def paint_stripes(painter, width, height):
        row_height = max(1, height // len(STRIPE_PERIODS))
        palettes = ((QColor(0, 0, 0), QColor(255, 255, 255)),
                    (QColor(30, 30, 30), QColor(235, 235, 235)),
                    (QColor("#ff0000"), QColor("#00ffff")),
                    (QColor("#00ff00"), QColor("#ff00ff")),
                    (QColor("#0000ff"), QColor("#ffff00")),
                    (QColor(30, 30, 30), QColor(235, 235, 235)))
        orientations = ("vertical", "horizontal", "diagonal")
        for row, period in enumerate(STRIPE_PERIODS):
            top = row * row_height
            bottom = height if row == len(STRIPE_PERIODS) - 1 else (row + 1) * row_height
            first, second = palettes[row]
            for section, orientation in enumerate(orientations):
                left, right = section * width // 3, (section + 1) * width // 3
                painter.setBrushOrigin(left, top)
                painter.fillRect(QRect(left, top, right - left, bottom - top),
                                 stripe_brush(period, orientation, first, second))
                painter.fillRect(left + 5, top + 4, min(180, right - left - 10), 19, QColor(0, 0, 0, 195))
                painter.setPen(QColor("white"))
                painter.setFont(QFont("monospace", 9, QFont.Weight.Bold))
                painter.drawText(left + 9, top + 17, f"{orientation} period={period}px")
            painter.setPen(QPen(QColor("#ff8c00"), 1))
            painter.drawLine(0, bottom - 1, width, bottom - 1)

    @staticmethod
    def paint_gradients(painter, width, height, phase):
        ramp_height = max(30, height // 11)
        ramps = (
            ("black → gray → white", (QColor(0, 0, 0), QColor(128, 128, 128), QColor(255, 255, 255))),
            ("red ↔ cyan", (QColor("#ff0000"), QColor("#00ffff"))),
            ("green ↔ magenta", (QColor("#00ff00"), QColor("#ff00ff"))),
            ("blue ↔ yellow", (QColor("#0000ff"), QColor("#ffff00"))),
        )
        for row, (label, colors) in enumerate(ramps):
            top = row * ramp_height
            gradient = QLinearGradient(0, top, width, top)
            if len(colors) == 3:
                gradient.setColorAt(0.0, colors[0]); gradient.setColorAt(0.5, colors[1]); gradient.setColorAt(1.0, colors[2])
            else:
                gradient.setColorAt(0.0, colors[0]); gradient.setColorAt(1.0, colors[1])
            painter.fillRect(0, top, width, ramp_height, gradient)
            painter.fillRect(5, top + 5, 210, 21, QColor(0, 0, 0, 190))
            painter.setPen(QColor("white")); painter.setFont(QFont("sans", 10, QFont.Weight.Bold))
            painter.drawText(10, top + 20, label)

        swatch_top = len(ramps) * ramp_height
        available = max(1, height - swatch_top)
        swatch_height = max(1, available // 2)
        for index, value in enumerate(GRAY_SWATCHES):
            row, column = divmod(index, 7)
            x0, x1 = column * width // 7, (column + 1) * width // 7
            y0 = swatch_top + row * swatch_height
            y1 = height if row == 1 else y0 + swatch_height
            rect = QRect(x0, y0, max(1, x1 - x0), max(1, y1 - y0))
            painter.fillRect(rect, QColor(value, value, value))
            text = QColor("white") if value < 128 else QColor("black")
            TestCanvas.label(painter, rect, f"encoded\n{value}", text, 12)
            painter.setPen(QPen(QColor("#ff8c00"), 1)); painter.drawRect(rect.adjusted(0, 0, -1, -1))

        # Deterministic animated marker; it does not change any exact swatch.
        marker_x = int(phase * max(1, width - 4))
        painter.setPen(QPen(QColor("#ff8c00"), 3))
        painter.drawLine(marker_x, 0, marker_x, swatch_top)

    @staticmethod
    def paint_shapes(painter, width, height):
        for index, (_name, label, _shape) in enumerate(SHAPES):
            row, column = divmod(index, 5)
            x0, x1 = column * width // 5, (column + 1) * width // 5
            y0, y1 = row * height // 2, (row + 1) * height // 2
            rect = QRect(x0, y0, max(1, x1 - x0), max(1, y1 - y0))
            dark = index % 2 == 0
            painter.fillRect(rect, QColor("#283347") if dark else QColor("#e8e1ce"))
            foreground = QColor("white") if dark else QColor("#111111")
            center = rect.center()
            painter.setPen(QPen(QColor("#ff8c00"), 2))
            for radius in (4, 10, 18):
                painter.drawEllipse(center, radius, radius)
            painter.drawLine(center.x() - 25, center.y(), center.x() + 25, center.y())
            painter.drawLine(center.x(), center.y() - 25, center.x(), center.y() + 25)
            TestCanvas.label(painter, rect.adjusted(8, 8, -8, -45),
                             f"F{index + 1}  {label}\nhotspot target ({center.x()},{center.y()})",
                             foreground, 11, Qt.AlignmentFlag.AlignHCenter | Qt.AlignmentFlag.AlignBottom)
            painter.setPen(QPen(foreground, 1)); painter.drawRect(rect.adjusted(0, 0, -1, -1))

    @staticmethod
    def paint_path(painter, width, height, phase):
        points = checkpoint_path(width, height)
        painter.fillRect(0, 0, width, height, QColor("#30343c"))
        painter.setPen(QPen(QColor("#8f9cad"), 1, Qt.PenStyle.DashLine))
        painter.drawPolyline(QPolygonF(points))
        for index, point in enumerate(points):
            painter.setBrush(QColor("#f0efe5") if index % 2 else QColor("#20252c"))
            painter.setPen(QPen(QColor("#ff8c00"), 2))
            painter.drawEllipse(point, 11, 11)
            painter.setPen(QColor("black") if index % 2 else QColor("white"))
            painter.setFont(QFont("monospace", 7, QFont.Weight.Bold))
            painter.drawText(QRectF(point.x() - 10, point.y() - 8, 20, 16), Qt.AlignmentFlag.AlignCenter, str(index + 1))

        path_position = phase * len(points)
        start_index = int(path_position) % len(points)
        end_index = (start_index + 1) % len(points)
        fraction = path_position - math.floor(path_position)
        start, end = points[start_index], points[end_index]
        marker = QPointF(start.x() + (end.x() - start.x()) * fraction,
                         start.y() + (end.y() - start.y()) * fraction)
        painter.setBrush(QColor("#00d9ff")); painter.setPen(QPen(QColor("white"), 2))
        painter.drawEllipse(marker, 7, 7)
        painter.fillRect(38, 38, min(520, width - 76), 58, QColor(0, 0, 0, 200))
        painter.setPen(QColor("white")); painter.setFont(QFont("sans", 11, QFont.Weight.Bold))
        painter.drawText(50, 61, "Physically follow checkpoints 1–24; no pointer input is injected")
        painter.drawText(50, 83, "Insets include 2, 8 and 32 logical pixels from output edges")


def run_self_test(args, logger):
    assert quadrant_split(1280, 800) == (550, 455)
    assert quadrant_split(800, 1280) == (344, 729)
    assert grid_cell_at(0, 0, 700, 500) == (0, 0)
    assert grid_cell_at(699, 499, 700, 500) == (4, 6)
    assert grid_cell_at(350, 250, 700, 500) == (2, 3)
    assert shape_tile_at(0, 0, 1000, 400) == 0
    assert shape_tile_at(999, 399, 1000, 400) == 9
    assert len(checkpoint_path(1280, 800)) == 24
    assert len(set((round(p.x(), 3), round(p.y(), 3)) for p in checkpoint_path(1280, 800))) == 24
    assert GRAY_SWATCHES[6:9] == (127, 128, 135)
    assert [stripe_bit(x, 0, 3, "vertical") for x in range(7)] == [0, 0, 0, 1, 1, 1, 0]
    assert PAGE_ORDER == ("quadrants", "grid", "stripes", "gradients", "shapes", "path")

    widget = TestCanvas(args, logger)
    for width, height in ((1280, 800), (800, 1280)):
        for page in PAGE_ORDER:
            image = QImage(width, height, QImage.Format.Format_ARGB32_Premultiplied)
            image.fill(QColor("magenta"))
            painter = QPainter(image)
            widget.paint_page(painter, width, height, page, 0.375)
            painter.end()
            assert not image.isNull()
            assert image.width() == width and image.height() == height
            assert image.pixelColor(width // 2, height // 2).alpha() == 255
    # Asymmetric quadrants must retain distinguishable corner content.
    image = QImage(1280, 800, QImage.Format.Format_ARGB32_Premultiplied)
    painter = QPainter(image)
    widget.paint_page(painter, 1280, 800, "quadrants", 0.0)
    painter.end()
    samples = {image.pixelColor(x, y).rgba() for x, y in ((120, 120), (900, 120), (120, 650), (900, 650))}
    assert len(samples) == 4
    logger.emit("self_test", result="passed", pages=list(PAGE_ORDER))
    logger.close()
    print("adaptive cursor canvas self-test passed")
    return 0


def select_screen(app, name):
    if not name:
        return None
    for screen in app.screens():
        if screen.name() == name:
            return screen
    available = ", ".join(screen.name() for screen in app.screens())
    raise ValueError(f"screen {name!r} not found; available: {available}")


def parse_args(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--page", choices=PAGE_ORDER + ("all",), default="all")
    parser.add_argument("--screen", help="exact Qt output name")
    parser.add_argument("--fullscreen", action="store_true")
    parser.add_argument("--expected-mode", choices=("disabled", "0", "1", "2", "3", "4"), default="disabled")
    parser.add_argument("--dwell", type=float, default=2.0, help="seconds per page with --page all")
    parser.add_argument("--seconds", type=float, default=0)
    parser.add_argument("--animate", action="store_true")
    parser.add_argument("--log-jsonl", metavar="FILE", help="write JSONL evidence, or - for stdout")
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--seed", type=int, default=1, help="reserved deterministic seed; must remain explicit")
    parser.add_argument("--shape", choices=tuple(LEGACY_SHAPE_ALIASES), default="arrow")
    return parser.parse_args(argv)


def main(argv=None):
    args = parse_args(argv)
    if args.seed != 1:
        print("warning: no generated random content currently uses --seed", file=sys.stderr)
    app = QApplication(sys.argv[:1])
    logger = JsonLogger(args.log_jsonl)
    if args.self_test:
        return run_self_test(args, logger)

    try:
        requested_screen = select_screen(app, args.screen)
    except ValueError as error:
        logger.emit("error", message=str(error))
        logger.close()
        print(error, file=sys.stderr)
        return 2

    canvas = TestCanvas(args, logger)
    canvas.show()
    app.processEvents()
    if requested_screen:
        handle = canvas.windowHandle()
        if handle:
            handle.setScreen(requested_screen)
        canvas.move(requested_screen.geometry().topLeft())
        app.processEvents()
    if args.fullscreen:
        canvas.showFullScreen()
    canvas.raise_()
    canvas.activateWindow()
    result = app.exec()
    canvas.log("exit", reason="event_loop", result=result)
    logger.close()
    return result


if __name__ == "__main__":
    raise SystemExit(main())
