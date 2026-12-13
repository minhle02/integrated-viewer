import {type AddressInfo, createServer, type Socket} from 'node:net';

/**
 * An adb server with one device, "abc", whose log is `log`. It speaks what the
 * program asks: a request is its length in four hex digits, then its name.
 */
export async function fakeAdb(log: string):
    Promise<{port: number; close: () => void}> {
  const sockets = new Set<Socket>();
  const block = (text: string) =>
      text.length.toString(16).padStart(4, '0') + text;
  const server = createServer((socket) => {
    sockets.add(socket);
    socket.on('error', () => {});
    let asked = '';
    socket.on('data', (data) => {
      asked += data.toString();
      while (asked.length >= 4) {
        const size = parseInt(asked.slice(0, 4), 16);
        if (asked.length < 4 + size) {
          return;
        }
        const service = asked.slice(4, 4 + size);
        asked = asked.slice(4 + size);
        socket.write('OKAY');
        if (service === 'host:track-devices') {
          socket.write(block('abc\tdevice\n'));
        } else if (service.startsWith('exec:logcat')) {
          socket.write(log);  // and the log goes on, saying nothing
        }
      }
    });
  });
  await new Promise<void>(
      (resolve) => server.listen(0, '127.0.0.1', resolve));
  return {
    port: (server.address() as AddressInfo).port,
    close: () => {
      sockets.forEach((socket) => socket.destroy());
      server.close();
    },
  };
}
