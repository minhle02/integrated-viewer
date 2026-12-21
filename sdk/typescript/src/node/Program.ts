import {type ChildProcessWithoutNullStreams, spawn} from 'node:child_process';
import {existsSync} from 'node:fs';
import {fileURLToPath} from 'node:url';

import {FrameKind} from '../FrameKind.js';

import {encodeFrame, FrameReader} from './Frames.js';
import {decodeLogRecord, type LogLevel, type LogRecord} from './LogRecords.js';

const STDERR_TAIL_LINES = 20;
/** How long the program has to stop after its stdin is closed. */
const CLOSE_WAIT_MS = 10_000;

export interface ProgramOptions {
  /** Where the logs of streams are written. With it, the program streams. */
  captureFolder?: string;
  /** Where the caches of a host's files are kept. */
  cacheFolder?: string;
  /** The most chatty that is logged. */
  logLevel?: LogLevel;
  /**
   * Threads that read and parse, from 1 to 256. Without it, the program's
   * default.
   */
  threads?: number;
  /**
   * The path of iv_logcat_host, or the words that start it. Without it: the variable
   * IV_ENGINE_PROGRAM, else the program in the package.
   */
  program?: string|string[];
}

function findProgram(program: ProgramOptions['program']): string[] {
  if (program !== undefined) {
    return typeof program === 'string' ? [program] : program;
  }
  const named = process.env['IV_ENGINE_PROGRAM'];
  if (named) {
    return [named];
  }
  const name = process.platform === 'win32' ? 'iv_logcat_host.exe' : 'iv_logcat_host';
  const packaged = fileURLToPath(new URL(`../../bin/${name}`, import.meta.url));
  if (existsSync(packaged)) {
    return [packaged];
  }
  throw new Error(
      `the program ${name} is not in the package: give \`program\`, or set ` +
      'IV_ENGINE_PROGRAM');
}

/**
 * The program iv_logcat_host, which holds the engine, over its stdin and stdout. A
 * viewer of it may name any file of this machine: a server that serves others
 * must not pass a viewer's messages on.
 */
export class Program {
  static start(options: ProgramOptions = {}): Program {
    const [command, ...words] = findProgram(options.program);
    words.push('--open-paths', '--log-level', options.logLevel ?? 'warning');
    if (options.threads !== undefined) {
      words.push('--threads', String(options.threads));
    }
    if (options.cacheFolder !== undefined) {
      words.push('--cache-folder', options.cacheFolder);
    }
    if (options.captureFolder !== undefined) {
      words.push('--streams', '--capture-folder', options.captureFolder);
    }
    return new Program(
        spawn(command!, words, {stdio: 'pipe', windowsHide: true}));
  }

  readonly #child: ChildProcessWithoutNullStreams;
  readonly #reader = new FrameReader();
  readonly #messages: ((kind: FrameKind, bytes: Uint8Array) => void)[] = [];
  readonly #logs: ((record: LogRecord) => void)[] = [];
  readonly #closes: ((why: string) => void)[] = [];
  readonly #stderr: string[] = [];
  #stderrLine = '';
  #closing = false;
  #ended = false;
  #failure: string|undefined;

  private constructor(child: ChildProcessWithoutNullStreams) {
    this.#child = child;
    // Both outputs are always read, so that the program never waits on them.
    child.stdout.on('data', (chunk: Buffer) => this.#read(chunk));
    child.stderr.setEncoding('utf8');
    child.stderr.on('data', (text: string) => this.#keep(text));
    // A pipe that breaks is told of by the end of the program.
    child.stdin.on('error', () => {});
    child.on('error', (error) => {
      this.#failure ??= `cannot run the program: ${error.message}`;
    });
    child.on('close', (code, signal) => this.#end(code, signal));
  }

  /** A message of the engine or of the streams. It is queued, and sent. */
  send(kind: FrameKind, bytes: Uint8Array): void {
    if (kind !== FrameKind.EngineMessage && kind !== FrameKind.StreamMessage) {
      throw new RangeError(`a viewer sends no frame of kind ${kind}`);
    }
    if (!this.#closing && !this.#ended) {
      this.#child.stdin.write(encodeFrame(kind, bytes));
    }
  }

  /** What the program says to the viewer. The bytes are passed on as they are. */
  onMessage(listener: (kind: FrameKind, bytes: Uint8Array) => void): void {
    this.#messages.push(listener);
  }

  onLog(listener: (record: LogRecord) => void): void {
    this.#logs.push(listener);
  }

  /** The program ended and `close` was not called. */
  onClose(listener: (why: string) => void): void {
    this.#closes.push(listener);
  }

  /** Stops the program. Settles once it is gone. */
  close(): Promise<void> {
    const gone = new Promise<void>((resolve) => {
      if (this.#ended) {
        resolve();
      } else {
        this.#child.once('close', () => resolve());
      }
    });
    if (!this.#closing) {
      this.#closing = true;
      this.#child.stdin.end();
      const kill = setTimeout(() => this.#child.kill('SIGKILL'), CLOSE_WAIT_MS);
      void gone.then(() => clearTimeout(kill));
    }
    return gone;
  }

  #read(chunk: Buffer): void {
    if (this.#failure !== undefined) {
      return;
    }
    this.#reader.feed(chunk);
    try {
      for (let frame = this.#reader.next(); frame !== undefined;
           frame = this.#reader.next()) {
        if (this.#closing) {
          continue;
        }
        if (frame.kind === FrameKind.EngineMessage ||
            frame.kind === FrameKind.StreamMessage) {
          for (const listener of this.#messages) {
            listener(frame.kind, frame.payload);
          }
        } else if (frame.kind === FrameKind.LogMessage) {
          const record = decodeLogRecord(frame.payload);
          if (record !== undefined) {
            for (const listener of this.#logs) {
              listener(record);
            }
          }
        }
      }
    } catch (error) {
      this.#failure = `the program sent what it must not: ${String(error)}`;
      this.#child.kill('SIGKILL');
    }
  }

  #keep(text: string): void {
    const lines = (this.#stderrLine + text).split(/\r?\n/);
    this.#stderrLine = lines.pop()!;
    this.#stderr.push(...lines);
    this.#stderr.splice(0, this.#stderr.length - STDERR_TAIL_LINES);
  }

  #end(code: number|null, signal: NodeJS.Signals|null): void {
    this.#ended = true;
    if (this.#closing) {
      return;
    }
    let why = this.#failure ??
        (this.#reader.midFrame() ?
             'the output of the program ended in the middle of a frame' :
             `the program ended with ${
                 signal === null ? `exit code ${code}` : `signal ${signal}`}`);
    const tail =
        this.#stderrLine ? [...this.#stderr, this.#stderrLine] : this.#stderr;
    if (tail.length > 0) {
      why += `\nits stderr:\n${tail.join('\n')}`;
    }
    for (const listener of this.#closes) {
      listener(why);
    }
  }
}
