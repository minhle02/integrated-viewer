"""The messages about the files, as virtual_files.fbs has them.

The Python twin of host/VirtualFileWire.h. To the program: FileAdded,
FileCompleted, FileFailed, FileRemoved. From it: FileWanted.
"""

from __future__ import annotations

from typing import NamedTuple, Union

import flatbuffers
import flatbuffers.util

from iv.host.fb import (
    Body,
    FileAdded as _FileAdded,
    FileCompleted as _FileCompleted,
    FileFailed as _FileFailed,
    FileRemoved as _FileRemoved,
    FileWanted as _FileWanted,
    Message as _Message,
)

from ._frames import FrameError

_IDENTIFIER = b"IVVF"


class FileAdded(NamedTuple):
    name: str
    disk_path: str
    identity: str


class FileCompleted(NamedTuple):
    name: str


class FileFailed(NamedTuple):
    name: str
    why: str


class FileRemoved(NamedTuple):
    name: str


class FileWanted(NamedTuple):
    name: str


FileMessage = Union[FileAdded, FileCompleted, FileFailed, FileRemoved, FileWanted]


def encode(message: FileMessage) -> bytes:
    builder = flatbuffers.Builder(256)
    if isinstance(message, FileAdded):
        name = builder.CreateString(message.name)
        path = builder.CreateString(message.disk_path)
        identity = builder.CreateString(message.identity)
        _FileAdded.Start(builder)
        _FileAdded.AddName(builder, name)
        _FileAdded.AddDiskPath(builder, path)
        _FileAdded.AddIdentity(builder, identity)
        body, kind = _FileAdded.End(builder), Body.Body.FileAdded
    elif isinstance(message, FileFailed):
        name = builder.CreateString(message.name)
        why = builder.CreateString(message.why)
        _FileFailed.Start(builder)
        _FileFailed.AddName(builder, name)
        _FileFailed.AddWhy(builder, why)
        body, kind = _FileFailed.End(builder), Body.Body.FileFailed
    else:
        table, kind = {
            FileCompleted: (_FileCompleted, Body.Body.FileCompleted),
            FileRemoved: (_FileRemoved, Body.Body.FileRemoved),
            FileWanted: (_FileWanted, Body.Body.FileWanted),
        }[type(message)]
        name = builder.CreateString(message.name)
        table.Start(builder)
        table.AddName(builder, name)
        body = table.End(builder)
    _Message.Start(builder)
    _Message.AddBodyType(builder, kind)
    _Message.AddBody(builder, body)
    builder.Finish(_Message.End(builder), file_identifier=_IDENTIFIER)
    return bytes(builder.Output())


def _text(value: object) -> str:
    if value is None:
        raise FrameError("a message about files lacks a text")
    return bytes(value).decode("utf-8", errors="replace")


def decode(payload: bytes) -> FileMessage:
    """Raises FrameError for bytes that are not a message about files."""
    try:
        if not flatbuffers.util.BufferHasIdentifier(payload, 0, _IDENTIFIER):
            raise FrameError("not a message about files")
        message = _Message.Message.GetRootAs(payload, 0)
        table = message.Body()
        kind = message.BodyType()
        if table is None:
            raise FrameError("a message about files has no body")
        classes = {
            Body.Body.FileAdded: _FileAdded.FileAdded,
            Body.Body.FileCompleted: _FileCompleted.FileCompleted,
            Body.Body.FileFailed: _FileFailed.FileFailed,
            Body.Body.FileRemoved: _FileRemoved.FileRemoved,
            Body.Body.FileWanted: _FileWanted.FileWanted,
        }
        if kind not in classes:
            raise FrameError("a message about files of a kind that is not known")
        body = classes[kind]()
        body.Init(table.Bytes, table.Pos)
        if kind == Body.Body.FileAdded:
            return FileAdded(_text(body.Name()), _text(body.DiskPath()), _text(body.Identity()))
        if kind == Body.Body.FileFailed:
            return FileFailed(_text(body.Name()), _text(body.Why()))
        return {
            Body.Body.FileCompleted: FileCompleted,
            Body.Body.FileRemoved: FileRemoved,
            Body.Body.FileWanted: FileWanted,
        }[kind](_text(body.Name()))
    except FrameError:
        raise
    except Exception as error:  # a buffer that is cut or wrong in any way
        raise FrameError(f"not a message about files: {error}") from error
