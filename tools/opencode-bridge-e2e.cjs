const assert = require("node:assert/strict");
const http = require("node:http");
const { spawn } = require("node:child_process");
const readline = require("node:readline");
const path = require("node:path");

const expected = "Teste de ditado no OpenCode.";
const exe = process.argv[2] || path.resolve(__dirname, "../build/ditado.exe");
const server = http.createServer((request, response) => {
  request.resume();
  request.on("end", () => {
    response.writeHead(200, { "content-type": "application/json; charset=utf-8" });
    response.end(JSON.stringify({
      jobId: "fake-e2e",
      texto: expected,
      semFala: false,
      modelo: "fake",
      estado: "succeeded",
    }));
  });
});

server.listen(0, "127.0.0.1", () => {
  const port = server.address().port;
  const child = spawn(exe, ["--opencode-bridge"], {
    stdio: ["pipe", "pipe", "pipe"],
    windowsHide: true,
    env: { ...process.env, DITADO_GATE_URL: `http://127.0.0.1:${port}` },
  });
  let result;
  const timeout = setTimeout(() => {
    child.kill();
    server.close();
    console.error("Bridge E2E timed out");
    process.exit(1);
  }, 15_000);

  readline.createInterface({ input: child.stdout }).on("line", (line) => {
    const event = JSON.parse(line);
    console.log(line);
    if (event.type === "hello") {
      child.stdin.write('{"type":"start","requestId":"fake-e2e","language":"pt"}\n');
    } else if (event.type === "recording") {
      setTimeout(() => child.stdin.write('{"type":"stop","requestId":"fake-e2e"}\n'), 400);
    } else if (event.type === "result") {
      result = event;
      child.stdin.write('{"type":"shutdown"}\n');
    } else if (event.type === "error") {
      child.stdin.write('{"type":"shutdown"}\n');
    }
  });

  child.on("exit", (code) => {
    clearTimeout(timeout);
    server.close();
    try {
      assert.equal(code, 0);
      assert.ok(result, "bridge did not return a result");
      assert.equal(result.text, expected);
      assert.equal(result.semFala, false);
      console.log(`Bridge fake-gate E2E passed: ${result.text}`);
    } catch (error) {
      console.error(error);
      process.exitCode = 1;
    }
  });
});
