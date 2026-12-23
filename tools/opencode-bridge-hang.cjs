// O servidor aceita o áudio e não responde. A ponte não pode ficar presa nele:
// 1) cancelar solta o pedido e o ditado seguinte grava e transcreve normalmente;
// 2) encerrar com uma transcrição pendurada termina na hora, sem esperar o servidor.
const assert = require("node:assert/strict");
const http = require("node:http");
const { spawn } = require("node:child_process");
const readline = require("node:readline");
const path = require("node:path");

const expected = "Teste de ditado no OpenCode.";
const exe = process.argv[2] || path.resolve(__dirname, "../build/ditado.exe");
const sockets = new Set();
let posts = 0;
const server = http.createServer((request, response) => {
  posts += 1;
  const silent = posts !== 2;  // só o segundo pedido recebe resposta
  request.resume();
  request.on("end", () => {
    if (silent) return;
    response.writeHead(200, { "content-type": "application/json; charset=utf-8" });
    response.end(JSON.stringify({ jobId: "fake-hang", texto: expected, semFala: false, modelo: "fake", estado: "succeeded" }));
  });
});
server.on("connection", (socket) => {
  sockets.add(socket);
  socket.on("close", () => sockets.delete(socket));
});

server.listen(0, "127.0.0.1", () => {
  const child = spawn(exe, ["--opencode-bridge"], {
    stdio: ["pipe", "pipe", "pipe"],
    windowsHide: true,
    env: { ...process.env, DITADO_GATE_URL: `http://127.0.0.1:${server.address().port}` },
  });
  const events = [];
  let shutdownAt = 0;
  const send = (value) => child.stdin.write(`${JSON.stringify(value)}\n`);
  const timeout = setTimeout(() => {
    child.kill();
    console.error("Bridge hang test timed out", JSON.stringify(events));
    process.exitCode = 1;
  }, 30_000);

  readline.createInterface({ input: child.stdout }).on("line", (line) => {
    const event = JSON.parse(line);
    events.push(event);
    console.log(line);
    const id = event.requestId;
    if (event.type === "hello") send({ type: "start", requestId: "hang-1", language: "pt" });
    else if (event.type === "recording") setTimeout(() => send({ type: "stop", requestId: id }), 400);
    else if (event.type === "transcribing" && id === "hang-1") setTimeout(() => send({ type: "cancel", requestId: id }), 1000);
    else if (event.type === "cancelled") send({ type: "start", requestId: "hang-2", language: "pt" });
    else if (event.type === "result") send({ type: "start", requestId: "hang-3", language: "pt" });
    else if (event.type === "transcribing" && id === "hang-3") {
      setTimeout(() => {
        shutdownAt = Date.now();
        send({ type: "shutdown" });
      }, 1000);
    } else if (event.type === "error") {
      send({ type: "shutdown" });
    }
  });

  child.on("exit", (code) => {
    clearTimeout(timeout);
    const exitMs = shutdownAt ? Date.now() - shutdownAt : -1;
    for (const socket of sockets) socket.destroy();
    server.close();
    try {
      assert.equal(code, 0);
      assert.deepEqual(events.filter((event) => event.type === "error"), []);
      assert.ok(events.some((event) => event.type === "cancelled" && event.requestId === "hang-1"));
      assert.ok(events.some((event) => event.type === "recording" && event.requestId === "hang-2"),
        "the dictation after a cancelled transcription must record");
      const result = events.find((event) => event.type === "result");
      assert.ok(result, "the second dictation did not return a result");
      assert.equal(result.requestId, "hang-2");
      assert.equal(result.text, expected);
      assert.ok(exitMs >= 0 && exitMs < 5000, `shutdown took ${exitMs} ms with a transcription hanging`);
      console.log(`Bridge hang test passed (shutdown in ${exitMs} ms)`);
    } catch (error) {
      console.error(error);
      process.exitCode = 1;
    }
  });
});
