// Builds this site's host.js, and serves the built folder, dist/web.
//
//   npm run build:host   src/host.ts into host.js, next to each page of
//                        dist/web: logcat-web/ and integrated-web/
//   npm run serve        HTTPS, with the headers that threads need
//   npm run serve:plain  HTTP, without them, as a server that knows nothing of
//                        this app: the service worker has to add them
//
// Serving changes nothing in the folder. It forwards /api, WebSockets too, to
// the backend, and /remote to the example host of the Python SDK, so that the
// page has one origin. The HTTPS certificate is made on
// the spot and signed by nobody, so the browser warns once. Browsers refuse
// service workers under such a certificate, which is why the headers are sent
// here.
import basicSsl from '@vitejs/plugin-basic-ssl';
import {defineConfig} from 'vite';

const BACKEND = 'http://127.0.0.1:7878';
// The example host of the Python SDK, for the example plugin remote-logs.
const REMOTE_HOST = 'http://127.0.0.1:8765';

export default defineConfig(({mode}) => {
  const plain = mode === 'plain';
  return {
    plugins: plain ? [] : [basicSsl()],
    build: {
      outDir: '../../../dist/web',
      // build:host names the folder of each app. The viewer is already there.
      emptyOutDir: false,
      // One file, with PacketMux's WASM inside it.
      lib: {entry: 'src/host.ts', formats: ['es'], fileName: () => 'host.js'},
      // Also for the import PacketMux makes only under Node.
      rolldownOptions: {output: {codeSplitting: false}},
    },
    preview: {
      host: 'localhost',
      port: plain ? 8080 : 8443,
      strictPort: true,
      proxy: {
        '/api': {target: BACKEND, ws: true, changeOrigin: true},
        '/remote': {target: REMOTE_HOST, ws: true, changeOrigin: true},
      },
      headers: plain ? {} : {
        'Cross-Origin-Opener-Policy': 'same-origin',
        'Cross-Origin-Embedder-Policy': 'require-corp',
      },
    },
  };
});
