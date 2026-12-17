// Test-only HTTP gate. It accepts Ditado's WAV POST and returns deterministic text.
const http = require("node:http");

const port = Number(process.env.DITADO_FAKE_GATE_PORT || 3099);
const text = process.env.DITADO_FAKE_TEXT || "Teste de ditado no OpenCode.";
const server = http.createServer((request, response) => {
  if (request.method !== "POST" || !request.url.startsWith("/v1/transcricao")) {
    response.writeHead(404, { "content-type": "application/json; charset=utf-8" });
    response.end(JSON.stringify({ error: "not_found", detail: "Fake gate only implements /v1/transcricao" }));
    return;
  }

  let size = 0;
  request.on("data", (chunk) => {
    size += chunk.length;
  });
  request.on("end", () => {
    response.writeHead(200, { "content-type": "application/json; charset=utf-8" });
    response.end(JSON.stringify({
      jobId: `fake-${Date.now()}`,
      texto: text,
      semFala: false,
      modelo: "fake",
      estado: "succeeded",
      duracaoAudioS: size / 32000,
    }));
  });
});

server.listen(port, "127.0.0.1", () => {
  console.log(`Fake gate listening at http://127.0.0.1:${port}`);
});
for (const signal of ["SIGINT", "SIGTERM"]) {
  process.on(signal, () => server.close(() => process.exit(0)));
}
