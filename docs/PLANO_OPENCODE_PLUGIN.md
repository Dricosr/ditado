# Ditado para OpenCode Desktop - plano de implementação

**Status:** implementado e validado pelo usuário no fluxo real do OpenCode
**Data do plano:** 16/12/2026
**Data da implementação:** 17/12/2026
**Evidências:** [TESTES_OPENCODE.md](TESTES_OPENCODE.md)
**Versão-alvo do app:** 0.4.0
**Versão-alvo do OpenCode:** 2.5.1
**Plataforma:** Windows 10/11 x64

## 1. Objetivo

Adicionar ao OpenCode Desktop um botão de microfone perto da caixa de texto da conversa. Ao clicar nele, o usuário fala; ao clicar novamente, o Ditado encerra a captura, envia o áudio ao gate existente e insere o texto transcrito na caixa de texto do OpenCode.

O texto deve aparecer como se tivesse sido digitado. O plugin não deve enviar a mensagem nem executar a ação de submit. O usuário continua podendo revisar, editar e apertar Enter.

O resultado final deve ser entregue em um instalador único:

`build\installer\ditado-setup.exe`

Esse instalador deve instalar ou atualizar, por usuário e sem UAC:

1. o aplicativo Windows `ditado.exe`;
2. o plugin `opencode-ditado`;
3. o bundle pré-compilado da GUI do OpenCode;
4. os ícones e entradas de menu necessários;
5. a configuração de detecção automática do plugin.

Não deve existir uma segunda instalação manual de npm, Bun ou Node no computador do usuário final.

## 2. Estado atual verificado

Repositório:

`E:\Cloud\Git\ai_projects\ditado`

Versão atual: `0.3.1`.

Fluxo atual do app:

```text
Ctrl+Shift+Space
  -> hook de teclado
  -> captura WASAPI
  -> WAV 16 kHz mono
  -> POST /v1/transcricao no gate
  -> texto
  -> SendInput ou clipboard no campo ativo
```

Arquivos principais:

- `src/main.cpp`: ciclo de vida, hotkey, máquina de estados, fila e worker;
- `src/audio.cpp`: captura WASAPI, downmix e resample;
- `src/gate.cpp`: chamada HTTP ao gate;
- `src/inject.cpp`: inserção por SendInput ou clipboard;
- `src/config.cpp`: `%APPDATA%\ditado\config.json`;
- `src/history.cpp`: histórico diário;
- `installer/ditado.iss`: instalador Inno Setup atual.

Ambiente verificado em 16/12/2026:

- OpenCode Desktop 2.5.1;
- CLI `opencode` no PATH atualizado para 2.5.1;
- pacote global `@opencode/cli@2.5.1`;
- o binário do PATH foi comparado com o release oficial `v2.5.1` do GitHub e possui o mesmo SHA-256;
- Node 24.12.0;
- npm 11.0.0;
- Bun não está instalado e não será necessário para o build proposto;
- Inno Setup 6 ou 7 é necessário para produzir o instalador.

O SDK `@opencode/plugin` 2.5.1 possui a exportação `./gui`. O SDK 2.1.4 não possui essa API. Por isso, a versão mínima aceita para a integração inicial é a 2.5.1, fixada em `package.json`, no build e no instalador.

## 3. Decisão de arquitetura

A melhor estratégia é manter toda a captura e a transcrição no executável C++ do Ditado e usar o plugin do OpenCode apenas como interface e ponte local.

Fluxo proposto

```text
OpenCode Desktop
  plugin GUI
    clique no microfone
      -> IPC principal do plugin
        -> ditado.exe --opencode-bridge
          -> captura WASAPI
          -> WAV 16 kHz mono
          -> gate
          -> JSON de resultado pelo stdout
      -> composer.insert(texto)
```

Essa decisão tem quatro vantagens:

1. não duplica a lógica de áudio e gate em TypeScript;
2. não usa `SendInput` para escrever no OpenCode;
3. não depende do foco global nem do campo que estiver ativo;
4. funciona mesmo se o app de bandeja não tiver sido aberto manualmente.

O executável será usado em dois modos:

- modo normal, com bandeja, hotkey global e inserção no campo ativo;
- modo bridge, iniciado pelo OpenCode, sem hotkey, sem tray e sem `SendInput`.

O modo bridge deve ser um processo filho do processo principal do plugin, não uma segunda instância independente. Ele será encerrado quando o plugin for desativado, recarregado ou o OpenCode fechar.

### 3.1 Alternativas rejeitadas

**Simular a hotkey atual**

Rejeitada. Depende do foco do campo, pode inserir texto na janela errada e não permite controlar com precisão o estado de gravação e transcrição.

**Capturar áudio diretamente no plugin TypeScript**

Rejeitada para a primeira versão. Duplicaria WASAPI, configuração, gate, erros, histórico e política de privacidade já implementados em C++.

**Criar um servidor HTTP local**

Rejeitada. Um processo filho com stdin/stdout é menor, não abre porta e tem ciclo de vida controlado pelo OpenCode.

**Usar apenas o modo TUI**

Rejeitada. O objetivo pedido é o botão na caixa de texto do OpenCode Desktop. A API de TUI pode receber um comando de voz futuro, mas não é a entrega principal.

## 4. Interface no OpenCode

A API pública atual permite registrar `ComposerPill`. O pill é renderizado na linha imediatamente acima do composer, ao lado dos estados de trabalho da sessão. Ele é a integração oficial mais próxima da caixa de texto disponível no SDK 2.5.1.

Comportamento visual:

- ocioso: ícone de microfone e texto "Ditar";
- iniciando: estado de carregamento;
- gravando: ícone de gravação e texto "Parar";
- transcrevendo: estado de carregamento e texto "Transcrevendo";
- erro: texto curto e ação de recuperação;
- outro ditado ativo: controle desabilitado com mensagem "Ditado em uso".

O botão deve aparecer apenas quando existir uma sessão e um composer disponíveis. Ele não deve aparecer em janelas web, sessões sem composer ou plataformas diferentes de Windows.

Ao receber o resultado, o plugin chama:

```ts
composer.insert(texto)
composer.focus()
```

`insert` preserva o texto já digitado e insere no ponto de cursor do usuário. O plugin nunca chama submit automaticamente.

Também serão registrados:

- comando de palette "Ditado: iniciar ou parar";
- comando de palette "Ditado: cancelar";
- atalho opcional, desligado por padrão, para não conflitar com o hotkey global `Ctrl+Shift+Space`;
- página de configurações com versão do plugin, versão do app Ditado, URL do gate, dispositivo e diagnóstico.

A documentação oficial da GUI é experimental e deve ser tratada como contrato de versão específica. O build deve falhar ou avisar claramente se a versão instalada do OpenCode for anterior a 2.5.1.

## 5. Contratos do processo bridge

### 5.1 Inicialização

O plugin inicia:

```text
ditado.exe --opencode-bridge
```

O processo deve:

1. carregar a mesma configuração de `%APPDATA%\ditado\config.json`;
2. preparar a captura de áudio;
3. escrever uma linha JSON de hello no stdout;
4. permanecer vivo aguardando comandos no stdin;
5. não iniciar tray, hotkey, fila global nem pending retry.

Exemplo de hello

```json
{
  "type": "hello",
  "protocol": 1,
  "appVersion": "0.4.0",
  "gateUrl": "http://192.168.18.150:3070",
  "device": "",
  "ready": true
}
```

### 5.2 Comandos

Iniciar captura:

```json
{
  "type": "start",
  "requestId": "uuid",
  "language": "pt"
}
```

Parar captura:

```json
{
  "type": "stop",
  "requestId": "uuid"
}
```

Cancelar:

```json
{
  "type": "cancel",
  "requestId": "uuid"
}
```

Fechar:

```json
{
  "type": "shutdown"
}
```

### 5.3 Eventos

Captura iniciada:

```json
{
  "type": "recording",
  "requestId": "uuid"
}
```

Transcrição concluída:

```json
{
  "type": "result",
  "requestId": "uuid",
  "text": "texto transcrito",
  "semFala": false,
  "jobId": "job-...",
  "durationSeconds": 3.2
}
```

Erro:

```json
{
  "type": "error",
  "requestId": "uuid",
  "code": "microphone_unavailable",
  "message": "Microfone indisponível",
  "retryable": true
}
```

Regras do protocolo:

- uma linha JSON por evento;
- UTF-8;
- sem logs humanos no stdout;
- logs vão para `%APPDATA%\ditado\logs`;
- `requestId` deve ser obrigatório em start, stop, cancel, result e error;
- o bridge aceita um ditado por vez;
- resultados de `requestId` cancelado ou desconhecido são descartados;
- linhas inválidas encerram o processo com código de erro;
- o plugin reinicia o bridge uma única vez e depois mostra erro ao usuário.

## 6. Mudanças no app C++

### 6.1 Novo modo `--opencode-bridge`

Criar `src/opencode_bridge.h` e `src/opencode_bridge.cpp`.

Responsabilidades:

- parsing das linhas JSON do stdin;
- serialização JSON do stdout;
- controle de estado idle, recording e transcribing;
- chamada de `audio::Start`, `audio::Stop` e `audio::Flush`;
- chamada de `gate::Transcrever`;
- cancelamento e descarte de resultados;
- encerramento limpo;
- códigos de erro estáveis.

`main.cpp` deve direcionar para o bridge antes de criar mutex de instância única, tray, hotkey ou pending retry. Isso evita que o processo do OpenCode seja bloqueado pelo app de bandeja.

### 6.2 Reutilização da configuração

O bridge deve ler o mesmo `config.json` do app:

- `url`;
- `idioma`;
- `modelo`;
- `dispositivo`;
- `prompt`;
- `threshold`;
- `min_silence_ms`;
- `speech_pad_ms`;
- `max_speech_s`;
- `beam`;
- `timeout_ms`;
- `label`;
- `app`;
- parâmetros avançados já existentes.

Não criar um segundo arquivo de configuração.

### 6.3 Inserção de texto

No modo bridge, nunca chamar `inject::Texto`.

O resultado retorna ao OpenCode. A inserção é responsabilidade exclusiva da GUI por meio de `composer.insert`.

### 6.4 Histórico

O bridge pode gravar o histórico existente, pois isso ajuda diagnóstico e não altera o fluxo. Deve incluir a origem quando o schema permitir evolução retrocompatível:

```json
{
  "quando": "21:48:03",
  "texto": "...",
  "jobId": "job-...",
  "modelo": "small",
  "duracaoS": 3.2,
  "origem": "opencode"
}
```

Leituras antigas devem continuar funcionando porque o campo novo é opcional.

### 6.5 Pending

O modo bridge não deve reler nem reenviar `%APPDATA%\ditado\pending`.

Motivo: um áudio antigo poderia ser inserido em uma conversa nova, sem relação com o pedido original. O retry pendente continua pertencendo ao app normal, somente quando a inserção por hotkey faz sentido.

### 6.6 Concorrência de microfone

Adicionar mutex nomeado ou outra primitiva de instância única da captura para impedir que o app de bandeja e o bridge iniciem WASAPI ao mesmo tempo.

Se a captura já estiver em uso:

```json
{
  "type": "error",
  "requestId": "uuid",
  "code": "microphone_busy",
  "message": "Outro Ditado está usando o microfone",
  "retryable": true
}
```

## 7. Plugin OpenCode

### 7.1 Pacote

Criar no repositório independente `Dricosr/opencode-plugins`, separado do app nativo:

```text
opencode-plugins/plugins/opencode-ditado/
  package.json
  package-lock.json
  tsconfig.json
  vite.config.ts
  src/
    server.ts
    gui.tsx
    contract.ts
    bridge.ts
    settings.tsx
    icons/
      microphone.svg
  test/
    bridge.test.ts
    contract.test.ts
```

`package.json` deve expor:

```json
{
  "name": "opencode-ditado",
  "version": "0.4.0",
  "type": "module",
  "exports": {
    ".": "./src/server.ts",
    "./gui-experimental": "./dist/gui-experimental.cjs"
  },
  "dependencies": {
    "@opencode/plugin": "2.5.1"
  }
}
```

Versões exatas são importantes porque a GUI é experimental.

### 7.2 Bundle

Usar o preset oficial:

```ts
import { defineConfig } from "vite";
import { gui } from "@opencode/plugin/gui/vite";

export default defineConfig({
  plugins: [gui()],
});
```

Saída obrigatória:

`opencode-plugins/plugins/opencode-ditado/dist/gui-experimental.cjs`

O bundle deve ser um CommonJS único, sem chunk dinâmico. Node, Electron, Solid, Effect e SDK do OpenCode são fornecidos pelo host quando a API os declara compartilhados.

### 7.3 Processo principal

`src/bridge.ts` deve:

- localizar `ditado.exe`;
- iniciar o processo com stdin/stdout pipe;
- validar o hello;
- fazer parse de uma linha JSON por vez;
- aplicar timeout de inicialização;
- encerrar o processo no cleanup;
- capturar stderr apenas para diagnóstico;
- nunca iniciar `cmd.exe` nem usar shell;
- usar caminho absoluto obtido da instalação ou das configurações.

Caminho padrão proposto:

`%LOCALAPPDATA%\Programs\ditado\ditado.exe`

A página de configurações deve permitir alterar esse caminho para desenvolvimento e instalação alternativa.

### 7.4 IPC

`src/contract.ts` deve declarar:

```ts
Ipc.define({
  id: "ditado.bridge",
  methods: {
    start: {},
    stop: {},
    cancel: {},
    status: {}
  }
})
```

O processo principal mantém o estado autoritativo. As janelas recebem mudanças por estado e eventos. Isso evita que duas janelas controlem o mesmo microfone ao mesmo tempo.

### 7.5 Composer

`src/gui.tsx` registra `ComposerPill`. O handler deve:

1. validar que há sessão atual;
2. obter o composer da tela atual;
3. iniciar ou parar o bridge;
4. aguardar `result`;
5. chamar `composer.insert(result.text)`;
6. chamar `composer.focus()`;
7. jamais enviar o prompt.

Se a sessão mudar durante a transcrição, o resultado deve ser descartado ou oferecido no painel de histórico, nunca inserido silenciosamente em outra conversa.

### 7.6 Instalação sem npm

O diretório oficial de descoberta global é:

```text
%USERPROFILE%\.config\opencode\plugins\
```

O instalador deve copiar o pacote fechado para:

```text
%USERPROFILE%\.config\opencode\plugins\opencode-ditado\
```

Como o diretório `plugins` é descoberto automaticamente, não é necessário editar `opencode.json` nem executar `npm install`.

A cópia final deve conter:

```text
opencode-ditado/
  package.json
  src/server.ts
  dist/gui-experimental.cjs
```

`node_modules` não deve ser copiado. As dependências de build não entram no pacote. A dependência `@opencode/plugin` é resolvida pelo host, conforme o modelo de plugin da documentação.

Se a descoberta automática não funcionar na versão-alvo durante os testes, o plano de fallback é adicionar ao `opencode.json` global:

```json
{
  "plugins": [
    "./plugins/opencode-ditado"
  ]
}
```

Esse fallback deve ser implementado com atualização idempotente e preserva JSONC/configurações existentes. A cópia direta permanece como estratégia preferida.

## 8. Instalador único

### 8.1 Arquivos instalados

O Inno Setup passará a copiar:

```text
%LOCALAPPDATA%\Programs\ditado\ditado.exe
%USERPROFILE%\.config\opencode\plugins\opencode-ditado\package.json
%USERPROFILE%\.config\opencode\plugins\opencode-ditado\src\server.ts
%USERPROFILE%\.config\opencode\plugins\opencode-ditado\dist\gui-experimental.cjs
```

O app de bandeja continua instalando como hoje.

### 8.2 Upgrade

O instalador deve:

- parar o bridge se ele estiver em execução;
- substituir arquivos com `ignoreversion`;
- preservar `config.json`, logs, histórico e pending;
- remover somente arquivos obsoletos do próprio plugin;
- não remover outros plugins do OpenCode;
- não exigir UAC;
- abrir o Ditado no final;
- oferecer opção para abrir a página de plugins do OpenCode, quando possível.

### 8.3 Desinstalação

A desinstalação deve:

- remover `%LOCALAPPDATA%\Programs\ditado`;
- remover `%USERPROFILE%\.config\opencode\plugins\opencode-ditado`;
- preservar `%APPDATA%\ditado` por padrão;
- oferecer uma página opcional "Remover configuração, histórico e áudios pendentes";
- nunca tocar em outros plugins.

### 8.4 Verificação pós-instalação

O build de release deve executar verificações automáticas:

- `ditado.exe --version` retorna 0.4.0;
- `ditado.exe --selftest` abre as opções;
- o log do servidor mostra o carregamento de `opencode-ditado/src/server.ts`;
- **Settings > Extensions > Plugins** mostra `opencode-ditado` no Desktop;
- o arquivo `dist/gui-experimental.cjs` existe;
- o caminho do plugin está dentro da pasta global de plugins;
- nenhum `node_modules` foi copiado;
- o bundle não contém import dinâmico;
- o instalador termina sem erro;
- a desinstalação remove apenas os diretórios do Ditado.

## 9. Build e release

### 9.1 Scripts propostos

Adicionar `package.json` raiz ou script dedicado para reproduzir o build em uma única ordem:

```text
npm --prefix ..\..\opencode-plugins\plugins\opencode-ditado ci
npm --prefix ..\..\opencode-plugins\plugins\opencode-ditado run typecheck
npm --prefix ..\..\opencode-plugins\plugins\opencode-ditado test
npm --prefix ..\..\opencode-plugins\plugins\opencode-ditado run build
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ISCC.exe installer\ditado.iss
```

O executável C++ deve ser compilado antes ou em paralelo com o bundle, mas o instalador só pode ser gerado depois dos dois.

### 9.2 Versionamento

A versão 0.4.0 deve aparecer em:

- `CMakeLists.txt`;
- `src/version.h.in` por template;
- `installer/ditado.iss`;
- `opencode-plugins/plugins/opencode-ditado/package.json`;
- hello do bridge;
- README e especificação.

Criar teste de consistência para impedir que uma versão fique atrás das outras.

### 9.3 GitHub Release

A release deve conter:

- `ditado-setup.exe`;
- SHA-256;
- notas destacando o plugin OpenCode;
- versão mínima do OpenCode 2.5.1;
- instruções de instalação e desinstalação;
- artefato de build reproduzível.

O instalador deve ser assinado se houver certificado de assinatura de código. Sem assinatura, o SmartScreen pode avisar; isso deve estar documentado.

## 10. Plano de implementação em fases

### Fase 1 - Prova de conceito da GUI

- criar pacote mínimo com `ComposerPill`;
- registrar botões de comando;
- inserir texto fixo no composer;
- confirmar que nada é enviado automaticamente;
- testar com OpenCode 2.5.1;
- validar caminho de descoberta global.

Critério de saída: o botão aparece e insere um texto de teste sem usar hotkey nem SendInput.

### Fase 2 - Bridge C++

- adicionar `--opencode-bridge`;
- implementar protocolo JSON;
- reutilizar `audio` e `gate`;
- bloquear `inject`, tray, hotkey e pending nesse modo;
- adicionar testes de parse e estados.

Critério de saída: uma linha `start`, uma linha `stop` e uma resposta `result` funcionam fora do OpenCode.

### Fase 3 - Integração plugin + bridge

- iniciar o executável pelo processo principal;
- validar hello e protocolo;
- propagar estados para as janelas;
- cancelar requests;
- tratar processo morto e timeout;
- impedir dois ditados simultâneos.

Critério de saída: clicar, falar e parar insere o texto real no composer correto.

### Fase 4 - UX e configurações

- ícone próprio;
- textos em português e inglês;
- estados de erro;
- página de configurações;
- seletor de dispositivo;
- atalho opcional;
- acessibilidade e foco.

Critério de saída: os erros são compreensíveis e não deixam o botão travado.

### Fase 5 - Instalador único

- atualizar `ditado.iss`;
- copiar bundle e `server.ts`;
- instalar no diretório global de plugins;
- upgrade e desinstalação limpos;
- testes em máquina sem Node/Bun.

Critério de saída: `ditado-setup.exe` instala app e plugin sem passos extras.

### Fase 6 - Testes e release

- testes automatizados;
- teste E2E com áudio real;
- teste com gate indisponível;
- teste com microfone ocupado;
- teste com OpenCode antigo;
- build reproduzível;
- SHA-256;
- GitHub Release v0.4.0.

## 11. Testes

### 11.1 Unitários C++

- parse de start, stop, cancel e shutdown;
- JSON inválido;
- requestId desconhecido;
- dois starts simultâneos;
- resultado após cancelamento;
- semFala;
- timeout;
- erro de rede;
- microfone ocupado;
- UTF-8 com acentos e emojis;
- shutdown fecha captura e processo.

### 11.2 Unitários TypeScript

- hello válido e inválido;
- protocolo incompatível;
- reconexão;
- estados do ComposerPill;
- suppressão de submit;
- troca de sessão durante transcrição;
- múltiplas janelas;
- cleanup do processo;
- caminhos de instalação.

### 11.3 Integração

Usar um gate fake local para eliminar variáveis de rede nos testes automatizados. Depois executar uma prova real com o gate configurado.

Cenários:

1. iniciar, falar "teste de ditado OpenCode", parar;
2. texto aparece uma única vez;
3. texto existente é preservado;
4. cursor fica após o texto inserido;
5. Enter não é enviado pelo plugin;
6. clicar durante transcrição não inicia outro pedido;
7. fechar OpenCode encerra o bridge;
8. desativar plugin encerra o bridge;
9. gate offline mostra erro e permite tentar novamente;
10. microfone usado por outro app mostra erro recuperável.

### 11.4 Matriz de versão

Testar obrigatoriamente:

- OpenCode 2.5.1: suporte completo;
- OpenCode 2.5.x anterior com API compatível: aceitar somente se typecheck e smoke test passarem;
- OpenCode 2.1.4: recusar com mensagem clara;
- OpenCode Web: não registrar GUI;
- OpenCode TUI: sem botão na primeira versão.

## 12. Segurança e privacidade

- o bridge só escuta stdin e stdout;
- não abre porta HTTP local;
- não usa shell;
- valida caminho do executável;
- valida protocolo e tamanho das linhas;
- não registra texto transcrito além do histórico já existente;
- não grava áudio fora das pastas já usadas pelo app;
- não reenvia pending no modo OpenCode;
- só envia áudio após o clique de parar;
- só insere na sessão que iniciou o pedido;
- não envia a mensagem automaticamente;
- não usa token no gate, mantendo o contrato atual documentado.

## 13. Critérios de aceite

A implementação está pronta quando:

1. `ditado-setup.exe` instala o app e o plugin sem UAC;
2. o OpenCode 2.5.1 detecta o plugin sem `npm install`;
3. o botão de microfone aparece perto do composer;
4. o primeiro clique inicia a captura;
5. o segundo clique para a captura;
6. o texto transcrito aparece na caixa de texto;
7. o texto existente não é apagado;
8. o prompt não é enviado automaticamente;
9. a sessão errada não recebe o resultado;
10. erros de gate e microfone são mostrados;
11. fechar ou desativar o plugin encerra o processo;
12. o instalador único contém app e plugin;
13. a desinstalação remove os arquivos do plugin sem afetar outros plugins;
14. os testes automatizados e o teste real com áudio passam.

## 14. Estrutura final esperada

```text
ditado/
  CMakeLists.txt
  README.md
  installer/
    ditado.iss
  src/
    main.cpp
    opencode_bridge.cpp
    opencode_bridge.h
    audio.cpp
    gate.cpp
    ...
  docs/
    ESPECIFICACAO.md
    PLANO_OPENCODE_PLUGIN.md
  build/
    installer/
      ditado-setup.exe
```

O plugin fica fora dessa árvore, no repositório `Dricosr/opencode-plugins`:

```text
opencode-plugins/
  plugins/
    opencode-ditado/
      package.json
      package-lock.json
      tsconfig.json
      vite.config.ts
      src/
        server.ts
        gui.tsx
        contract.ts
        bridge.ts
        settings.tsx
        icons/microphone.svg
      test/
        bridge.test.ts
        contract.test.ts
        native-e2e.test.ts
```

## 15. Riscos e mitigação

| Risco | Impacto | Mitigação |
|---|---|---|
| API GUI experimental mudar | plugin para de carregar | pin exato 2.5.1, typecheck e smoke test no release |
| dois processos usarem o microfone | captura falha | mutex de captura e código `microphone_busy` |
| sessão mudar durante transcrição | texto na conversa errada | descartar resultado ou oferecer explicitamente no histórico |
| usuário instalar OpenCode antigo | GUI indisponível | detecção de versão e mensagem clara |
| instalação npm manual necessária | experiência quebrada | bundle CJS e cópia na pasta global de plugins |
| stdout poluído por logs | protocolo inválido | logs apenas em arquivo, JSON puro no stdout |
| upgrade com app aberto | arquivo em uso | fechar bridge antes de substituir arquivos |
| desinstalação apagar dados do usuário | perda de configuração/histórico | preservar `%APPDATA%\ditado` por padrão |

## 16. Fora do escopo desta versão

- ditado contínuo sem clique;
- streaming de áudio;
- VAD local;
- tradução;
- modelo local de speech recognition;
- integração TUI;
- suporte macOS/Linux;
- instalação automática do OpenCode;
- envio automático da mensagem;
- edição de texto reconhecido antes da inserção;
- seleção visual de trecho do prompt para substituição;
- múltiplos ditados simultâneos.

## 17. Próxima ação de implementação

Começar pela Fase 1 e pela Fase 2 em paralelo, mas sem gerar o instalador antes das duas estarem integradas:

1. pacote mínimo do plugin com `ComposerPill` e texto de teste;
2. modo `--opencode-bridge` com protocolo JSON e gate fake;
3. integração real;
4. depois UX, instalador e release.

Essa ordem reduz o risco técnico principal antes de mexer no instalador: comprovar que o OpenCode 2.5.1 aceita a GUI e que o bridge consegue entregar o resultado ao composer correto.