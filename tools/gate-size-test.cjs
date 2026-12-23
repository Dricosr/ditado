// Um audio maior que 64 MB chega inteiro ao servidor (o app cortava antes de enviar ate a 0.5.0).
const assert = require("node:assert/strict");
const http = require("node:http");
const path = require("node:path");
const { spawn } = require("node:child_process");

const exe = process.argv[2] || path.resolve(__dirname, "../build/gate-size-test.exe");
const MB = 80;
let received = 0;
const server = http.createServer((request, response) => {
  request.on("data", (chunk) => { received += chunk.length; });
  request.on("end", () => {
    response.writeHead(200, { "content-type": "application/json; charset=utf-8" });
    response.end(JSON.stringify({ jobId: "size", texto: "ok", semFala: false }));
  });
});
server.listen(0, "127.0.0.1", () => {
  const child = spawn(exe, [`http://127.0.0.1:${server.address().port}`, String(MB)], { stdio: "inherit", windowsHide: true });
  child.on("error", (error) => { console.error(error); process.exit(1); });
  child.on("exit", (code) => {
    server.close();
    assert.equal(code, 0);
    assert.equal(received, MB * 1024 * 1024);
    console.log(`Audio de ${MB} MB recebido inteiro`);
  });
});
