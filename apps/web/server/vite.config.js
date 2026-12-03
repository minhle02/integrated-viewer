// Serves the built folder, dist/web, as a static site: nothing is bundled or
// changed.
//
//   npm run serve        HTTPS, with the headers that threads need
//   npm run serve:plain  HTTP, without them, as a server that knows nothing of
//                        this app: the service worker has to add them
//
// The HTTPS certificate is made on the spot and signed by nobody, so the
// browser warns once. Browsers refuse service workers under such a
// certificate, which is why the headers are sent here.
import basicSsl from '@vitejs/plugin-basic-ssl';
import {defineConfig} from 'vite';

export default defineConfig(({mode}) => {
  const plain = mode === 'plain';
  return {
    plugins: plain ? [] : [basicSsl()],
    build: {outDir: '../../../dist/web'},
    preview: {
      host: 'localhost',
      port: plain ? 8080 : 8443,
      strictPort: true,
      headers: plain ? {} : {
        'Cross-Origin-Opener-Policy': 'same-origin',
        'Cross-Origin-Embedder-Policy': 'require-corp',
      },
    },
  };
});
