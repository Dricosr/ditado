# Evidências de teste do Ditado para OpenCode

Data: 17/12/2026
Versão: 0.4.1
OpenCode Desktop/Rune: 2.6.3

## Build completo

Comando:

```bat
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build-release.ps1
```

Resultados:

- `npm ci`: sucesso, 309 pacotes de desenvolvimento;
- TypeScript `tsc --noEmit`: sucesso;
- Vitest: 2 arquivos, 13 testes aprovados; E2E nativo separado;
- Vite: `dist/gui-experimental.cjs`, 20,75 kB, gzip 6,53 kB;
- CMake/Ninja: `ditado.exe` compilado com `/W4`;
- CTest `opencode-protocol`: aprovado;
- `audio-thread-test`: duas capturas com Stop em thread diferente, 4.800 e 2.720 amostras, mutex liberado;
- bridge smoke: hello, status e shutdown aprovados;
- E2E nativo com gate fake: aprovado;
- E2E TypeScript + executável nativo: 1 teste aprovado;
- Inno Setup 7.1.0: instalador criado com sucesso.

## Protocolo e áudio

Foram verificados:

- `start`, `stop`, `cancel`, `status` e `shutdown`;
- `hello`, `recording`, `transcribing`, `result`, `error` e `cancelled`;
- captura WASAPI real com gate real, retornando `semFala=true` em ambiente silencioso;
- captura com gate local controlado, retornando `Teste de ditado no OpenCode.`;
- cancelamento durante transcrição sem resultado atrasado;
- duas instâncias simultâneas, com a segunda recebendo `microphone_busy`;
- resposta `{"error":123}` do gate, convertida em `internal_error` sem derrubar o processo;
- desinstalação e reinstalação sem alterar o gate salvo pelo usuário.

Exemplo do E2E com o executável instalado:

```json
{"type":"recording","requestId":"fake-e2e"}
{"type":"transcribing","requestId":"fake-e2e"}
{"type":"result","requestId":"fake-e2e","text":"Teste de ditado no OpenCode.","semFala":false}
```

O teste TypeScript usa `DitadoBridge` real, sem mock do processo, e confirma a sequência:

```text
recording -> transcribing -> result
```

## Instalador

Artefato:

`build\installer\ditado-setup.exe`

Tamanho: 3.357.987 bytes.

SHA-256:

```text
fc836dbf6f6c70db921697a5084d8e65829959b9783dde737045b24b6135b876
```

O arquivo `ditado-setup.exe.sha256` foi comparado com o hash do binário e confere.

Verificações executadas:

1. upgrade com Ditado da bandeja aberto: código 0;
2. instalação final de app, `server.ts` e bundle GUI: código 0;
3. desinstalação silenciosa: código 0;
4. `%LOCALAPPDATA%\Programs\ditado` removido;
5. `%USERPROFILE%\.config\opencode\plugins\opencode-ditado` removido;
6. `%APPDATA%\ditado\config.json` preservado;
7. reinstalação limpa: código 0;
8. bridge do executável reinstalado passou no E2E;
9. `node_modules` não foi incluído no pacote;
10. nenhum import dinâmico foi encontrado no bundle GUI;
11. desinstalação com o Ditado aberto, sem fechamento manual: código 0, app e plugin removidos e configuração preservada.

Logs temporários:

- `C:\Users\drico\AppData\Local\Temp\opencode\ditado-install-final-upgrade.log`;
- `C:\Users\drico\AppData\Local\Temp\opencode\ditado-uninstall-test.log`;
- `C:\Users\drico\AppData\Local\Temp\opencode\ditado-install-final-clean.log`;
- `C:\Users\drico\AppData\Local\Temp\opencode\ditado-uninstall-open-test.log`.

## Carregamento no OpenCode

O servidor 2.5.1 registra:

```text
msg="loading plugin"
id="C:\Users\drico\.config\opencode\plugins\opencode-ditado"
entrypoint=file:///C:/Users/drico/.config/opencode/plugins/opencode-ditado/src/server.ts
```

O servidor também observa `dist/gui-experimental.cjs`. Não foram encontrados erros do Ditado nos logs do Desktop após a instalação final.

`opencode plugin list` não é usado como verificação para esse caso porque o comando não enumera o plugin local descoberto automaticamente por diretório. A verificação válida é o log do servidor e **Settings > Extensions > Plugins** no Desktop.

## Aceite visual e funcional do usuário: aprovado

O Windows estava em `LockApp - Windows Default Lock Screen` durante a tentativa inicial de E2E visual. Depois, o usuário desbloqueou a sessão e executou o fluxo real no OpenCode Desktop.

Em 17/12/2026, o usuário confirmou:

> Excelente. Acabei de testar. Inclusive, essa própria mensagem está sendo feita com o ditado dentro do Open Code. Então, isso já serve como teste.

Essa mensagem foi digitada pelo próprio plugin no composer e constitui o aceite E2E do fluxo completo:

```text
clique em Ditar -> fala real do usuário -> Parar -> gate -> texto no composer do OpenCode
```

Com isso, a pendência visual está encerrada e a versão 0.4.0 está validada pelo usuário no ambiente de uso real.

## Separação do repositório do plugin

O plugin foi movido para `E:\Cloud\Git\opencode-plugins\plugins\opencode-ditado`, no repositório remoto `Dricosr/opencode-plugins`. O diretório `opencode-plugin` foi removido da árvore do Ditado. A publicação foi confirmada no remoto em `8d7719d290d7ed6c35c9ab7acd9188791bb6b542` (`main`).

A separação foi validada da seguinte forma:

- 15 arquivos-fonte copiados com hashes idênticos, sem `node_modules`, `dist` ou `coverage`;
- `scripts/build-release.ps1` executado com sucesso usando exclusivamente o novo caminho;
- typecheck, 13 testes unitários, bundle, CTest, áudio e E2E nativo aprovados;
- instalador gerado e executado com código 0;
- bundle instalado e bundle do novo repositório com SHA-256 `6a45a24707938101a3b77b2e803d32d41e90ae71a833472c0dc7930ef9b228cc` nos dois locais;
- `test:native` aprovado novamente usando o executável instalado;
- `PluginRoot` e `OPENCODE_DITADO_PLUGIN_DIR` permitem outros layouts de checkout.

## Migração Rune/Psychoscript e E2E final

Em 18/12/2026, o Rune passou a rejeitar o antigo bundle Electron `.cjs` com o aviso `legacy Electron .cjs GUI bundle is no longer supported; migrate to Psychoscript plugin.toml`. A GUI foi reescrita para `gui/plugin.toml` e JavaScript CommonJS, sem Vite e sem Solid.

Validação final:

- typecheck da GUI e do servidor: aprovado;
- 5 testes do adaptador Psychoscript: aprovados;
- E2E nativo com `gui/bridge.js` e `ditado.exe` real: aprovado;
- cena `Composer/Dictation` com `Start dictation` visível: aprovada;
- instalação em `%USERPROFILE%\.config\opencode\plugins\opencode-ditado` e `%APPDATA%\rune-opencode.stable\plugins\ditado`;
- prompt de confiança `Enable plugin "Ditado"?` aceito com a capacidade `process`;
- atalho `Ctrl+Shift+M` iniciou e encerrou a gravação com o composer focado;
- `Composer.InsertText` inseriu `Teste de ditado no OpenCode.` no prompt real;
- o prompt não foi enviado automaticamente.

A inserção só funciona se o comando tiver `editable: true`, necessário para aceitar o atalho com o editor focado.

## Bandeja, início com o Windows e tema escuro

Em 18/12/2026 o app da bandeja não estava rodando: a instalação silenciosa o encerrava e, por `skipifsilent`, não o reabria. Verificações após a correção:

- instalação `/VERYSILENT`: código 0 e `ditado.exe --autostart` rodando ao final;
- `HKCU\...\Run\ditado` = `"%LOCALAPPDATA%\Programs\ditado\ditado.exe" --autostart`;
- log `ícone marcado como visível na barra de tarefas` e `IsPromoted=1`; ícone conferido em captura da barra de tarefas, fora do menu `^`;
- broadcast `TaskbarCreated` simulado: log `barra de tarefas recriada: recolocando o ícone`;
- segunda instância sem argumentos abriu as Opções na instância existente, sem criar outro processo;
- Opções (`--selftest`), Histórico (`--historico`), lista suspensa e menu da bandeja conferidos por captura de tela no tema escuro.

O início no boot em si não foi exercitado com uma reinicialização da máquina.

## Observação de dependências

O `npm audit` reporta advisories na árvore de desenvolvimento do SDK 2.5.1. O instalador não copia `node_modules` nem essa árvore para o usuário final. Não foi aplicado `audit fix --force`, pois o SDK precisa permanecer fixado na versão compatível com a GUI experimental.