const assert = require("node:assert/strict");
const { spawn } = require("node:child_process");
const readline = require("node:readline");
const path = require("node:path");

const withMicrophone = process.argv.includes("--mic");
const exeArgument = process.argv.slice(2).find((argument) => !argument.startsWith("--"));
const exe = exeArgument || path.resolve(__dirname, "../build/ditado.exe");
const child = spawn(exe, ["--opencode-bridge"], {
  stdio: ["pipe", "pipe", "pipe"],
  windowsHide: true,
});
const events = [];
let failed;

const timeout = setTimeout(() => {
  failed = new Error("bridge smoke test timed out");
  child.kill();
}, withMicrophone ? 130_000 : 10_000);

function send(value) {
  child.stdin.write(`${JSON.stringify(value)}\n`);
}

readline.createInterface({ input: child.stdout }).on("line", (line) => {
  const event = JSON.parse(line);
  events.push(event);
  console.log(line);
  if (event.type === "hello") {
    assert.equal(event.protocol, 1);
    assert.equal(event.ready, true);
    send({ type: "status" });
    return;
  }
  if (event.type === "status") {
    assert.equal(event.phase, "idle");
    if (withMicrophone) {
      send({ type: "start", requestId: "smoke-native", language: "pt" });
    } else {
      send({ type: "shutdown" });
    }
    return;
  }
  if (event.type === "recording") {
    setTimeout(() => send({ type: "stop", requestId: "smoke-native" }), 1500);
    return;
  }
  if (event.type === "result" || event.type === "error") {
    if (event.type === "result") assert.equal(event.requestId, "smoke-native");
    send({ type: "shutdown" });
  }
});

child.stderr.on("data", (data) => process.stderr.write(data));
child.on("error", (error) => {
  failed = error;
  clearTimeout(timeout);
});
child.on("exit", (code) => {
  clearTimeout(timeout);
  try {
    if (failed) throw failed;
    assert.equal(code, 0);
    assert.equal(events[0].type, "hello");
    assert.ok(events.some((event) => event.type === "status"));
    if (withMicrophone) {
      assert.ok(events.some((event) => event.type === "recording"));
      assert.ok(events.some((event) => event.type === "transcribing"));
      assert.ok(events.some((event) => event.type === "result" || event.type === "error"));
    }
    console.log("Bridge smoke test passed");
  } catch (error) {
    console.error(error);
    process.exitCode = 1;
  }
});
