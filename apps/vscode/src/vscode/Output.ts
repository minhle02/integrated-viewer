// The window's output channel: the logs of every tab's program.

import type {LogRecord} from 'ivlogcat/node';
import * as vscode from 'vscode';

export class Output {
  readonly channel: vscode.LogOutputChannel;

  constructor() {
    this.channel = vscode.window.createOutputChannel('Log Viewer', {log: true});
  }

  record(record: LogRecord, tab: string): void {
    const text = `[${tab}] ${record.text}${
        record.dropped > 0 ? ` (${record.dropped} records lost before)` : ''}`;
    switch (record.level) {
      case 'fatal':
      case 'error':
        this.channel.error(text);
        break;
      case 'warning':
        this.channel.warn(text);
        break;
      case 'info':
        this.channel.info(text);
        break;
      case 'debug':
        this.channel.debug(text);
        break;
      case 'verbose':
        this.channel.trace(text);
        break;
    }
  }

  dispose(): void {
    this.channel.dispose();
  }
}
