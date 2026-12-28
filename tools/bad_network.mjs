// A bad connection to a test server: node tools/bad_network.mjs <port> <server's port> [percent of requests in trouble]
// Requests are refused, lost before or after the server got them, or late. Watches break off after some seconds.
import http from 'node:http';

const [port, target, percent = 10] = process.argv.slice(2).map(Number);
const counts = {};
http.createServer((request, response) => {
  const isWatch = request.url.startsWith('/api/watch');
  const isAction = request.url.startsWith('/api/functions/');
  const chance = Math.random() * 100;
  const trouble = isWatch ? 'break' : chance >= percent ? null : ['refuse', 'lose request', 'lose answer', 'delay'][Math.floor(Math.random() * 4)];
  if (trouble) counts[trouble] = (counts[trouble] ?? 0) + 1;
  if (trouble === 'refuse' && isAction) return response.writeHead(400).end();
  if (trouble === 'lose request') return request.socket.destroy();
  const send = () => {
    const forward = http.request({ port: target, host: '127.0.0.1', path: request.url, method: request.method, headers: { ...request.headers, host: `127.0.0.1:${target}` } }, (answer) => {
      if (trouble === 'lose answer') { answer.resume(); return request.socket.destroy(); }
      response.writeHead(answer.statusCode, answer.headers);
      answer.pipe(response);
    });
    forward.on('error', () => request.socket.destroy());
    response.on('close', () => forward.destroy());
    request.pipe(forward);
  };
  if (isWatch) setTimeout(() => request.socket.destroy(), 5000 + Math.random() * 40000);
  setTimeout(send, trouble === 'delay' ? 2000 + Math.random() * 4000 : 0);
}).listen(port, '127.0.0.1');
setInterval(() => console.log(new Date().toISOString(), JSON.stringify(counts)), 30000);
