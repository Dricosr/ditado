// Com o endereco local fora do ar, o audio vai para a reserva pelo servico de login da maquina:
// com o nome do app e sem chave nenhuma. Sem login, a mensagem diz o que fazer.
const assert = require("node:assert/strict");
const http = require("node:http");
const path = require("node:path");
const { execFile } = require("node:child_process");

const exe = process.argv[2] || path.resolve(__dirname, "../build/gate-size-test.exe");
const seen = [];
let logged = true;
const server = http.createServer((request, response) => {
  request.resume();
  request.on("end", () => {
    seen.push(request);
    response.writeHead(logged ? 200 : 503, { "content-type": "application/json; charset=utf-8" });
    response.end(JSON.stringify(logged ? { jobId: "login", texto: "ok", semFala: false } : { error: "not_logged_in" }));
  });
});
const run = () => new Promise((resolve) => {
  execFile(exe, ["http://127.0.0.1:9", "1", `http://127.0.0.1:${server.address().port}/api/gate`], { windowsHide: true }, (error, stdout) => resolve({ code: error ? error.code : 0, stdout }));
});
server.listen(0, "127.0.0.1", async () => {
  try {
    const ok = await run();
    assert.equal(ok.code, 0, ok.stdout);
    assert.match(ok.stdout, /via=gate/);
    assert.match(seen[0].url, /^\/api\/gate\/v1\/transcricao\?/);
    assert.equal(seen[0].headers["x-penseira-app"], "ditado");
    assert.equal(seen[0].headers["x-agent-key"], undefined);
    logged = false;
    const off = await run();
    assert.equal(off.code, 1);
    assert.match(off.stdout, /penseira login/);
    console.log("Reserva pelo login da maquina, sem chave");
  } catch (error) { console.error(error); process.exitCode = 1; } finally { server.close(); }
});
