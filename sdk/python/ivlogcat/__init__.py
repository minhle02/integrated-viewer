"""ivlogcat: the IntegratedViewer logcat engine, for a host's server.

A host serves logs to viewers in the browser. It keeps one Engine for each
connected viewer, and passes bytes between the two: what the viewer sends goes
to Engine.post, and what Engine.drain gives goes to the viewer. How the bytes
travel, and who may connect, is the host's to choose.

An Engine is a process: the program iv_logcat_host, which the package holds. A
crash in it ends one viewer, and not the host.

The engine reads the host's logs through a VirtualFileSystem. The host adds
each log by name with an identity, before it has the log, then completes it
once it is whole on disk. The engine asks for an identity at once, to find the
log's cache, and opens a log only when its cache does not hold all of it:
opening waits until the host completes the log, and on_open tells the host
that one is wanted.

    files = ivlogcat.VirtualFileSystem()
    files.on_open(lambda name: start_getting(name))
    files.add("T123/first.log", "/data/T123/first.log", identity="T123:9f3c:52114")
    with ivlogcat.Engine(files, on_wake=wake, cache_folder="/data/caches") as engine:
        engine.post(request)  # a viewer's bytes
        while (batch := engine.drain()) is not None:
            send_to_viewer(batch)

on_open and on_wake are called on the thread that reads the engine, and must
not block for long: hand the work to the host's own loop. Engine.close stops
the engine; a log it waits for is given up. If the process ends when it should
not, post and drain raise EngineError.

The program's log goes to Python's logging, as the logger "ivlogcat.engine",
and what it writes to stderr as "ivlogcat.engine.stderr".

The messages are FlatBuffers of the schema logcat.fbs. ivlogcat.wire holds
the classes of its Python code, for a host that wants to look into them:

    message = ivlogcat.wire.Message.GetRootAs(data)
    if message.BodyType() == ivlogcat.wire.Body.RequestBody: ...

A host that makes messages, rather than passing on the viewer's, uses the
builder functions of the modules of iv.logcat.wire.fb, such as
OpenFiles.Start, with a flatbuffers.Builder, and ends each with the file
identifier b"IVLE".

The files a viewer opens are FileRefs: the host's are those of the volume
wire.VolumeId.Host, whose path is the name the host added.
"""

import importlib
import pkgutil
import types

import iv.logcat.wire.fb
from ivlogcat._engine import Engine, EngineError
from ivlogcat._virtual_files import VirtualFileSystem


def _classes_of(package):
    """Each class of the schema, from the module of the same name."""
    classes = types.SimpleNamespace()
    for module in pkgutil.iter_modules(package.__path__):
        loaded = importlib.import_module(f"{package.__name__}.{module.name}")
        setattr(classes, module.name, getattr(loaded, module.name))
    return classes


wire = _classes_of(iv.logcat.wire.fb)

__all__ = ["Engine", "EngineError", "VirtualFileSystem", "wire"]
