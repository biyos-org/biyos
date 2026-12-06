import os
import signal
import socket
import threading
from collections.abc import Callable
from contextlib import suppress
from functools import partial
from typing import TypeVar

T = TypeVar("T")


def watched(
    request: Callable[[], None], function: Callable[..., T], *arguments: object
) -> T:
    if threading.current_thread() is not threading.main_thread():
        return function(*arguments)
    reader, writer = socket.socketpair()
    writer.setblocking(False)
    seen = bytearray()
    previous: list[int] = []
    watcher = _started(writer, previous, (reader, seen, request))
    if watcher is None:
        reader.close()
        writer.close()
        return function(*arguments)
    try:
        return function(*arguments)
    finally:
        try:
            for fd in previous:
                signal.set_wakeup_fd(fd)
        finally:
            with suppress(OSError):
                writer.shutdown(socket.SHUT_WR)
            try:
                watcher.join()
            finally:
                _forward(previous, seen)
        writer.close()


def _started(
    writer: socket.socket, previous: list[int], arguments: tuple[object, ...]
) -> threading.Thread | None:
    try:
        _register(writer, previous)
        watcher = threading.Thread(target=_watch, args=arguments, daemon=True)
        watcher.start()
    except BaseException as error:
        for fd in previous:
            signal.set_wakeup_fd(fd)
        if isinstance(error, ValueError):
            return None
        raise
    return watcher


def _register(writer: socket.socket, previous: list[int]) -> None:
    swap = partial(signal.set_wakeup_fd, warn_on_full_buffer=False)
    previous.extend(map(swap, [writer.fileno()]))


def _watch(
    reader: socket.socket, seen: bytearray, request: Callable[[], None]
) -> None:
    with reader:
        while data := reader.recv(1):
            seen.extend(data)
            if data[0] == signal.SIGINT:
                request()


def _forward(previous: list[int], seen: bytearray) -> None:
    if os.name != "posix" or not seen:
        return
    for fd in previous:
        if fd >= 0:
            with suppress(OSError):
                os.write(fd, seen)
