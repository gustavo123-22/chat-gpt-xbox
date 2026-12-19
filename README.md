# Chat GPT Xbox 360 — projeto conectado

Projeto-base para cliente Xbox 360 homebrew usando XSDK + backend OpenAI.
**Não é um aplicativo final compilado ou testado em console.** O backend é executável;
o cliente ainda precisa da camada de renderização XSDK e de rede HTTPS validada na versão do SDK.

## Conteúdo
- `server/`: API FastAPI com conversas, mensagens, projetos e OpenAI Responses API.
- `console/`: modelo inicial de estado, teclado virtual lógico e ponto de integração CMake/XSDK.
- `.github/workflows/backend-check.yml`: valida sintaxe do backend.

## Backend
Veja `server/README.md`. Configure `OPENAI_API_KEY` e `APP_TOKEN` no ambiente do servidor.
Nunca coloque a chave OpenAI no GitHub ou no XEX.

## XSDK
Use o SDK de https://github.com/xenosworks/xsdk e siga o guia upstream. O ZIP não contém o SDK.
A geração de XEX depende da versão/ambiente XSDK instalado e ainda requer validar o CMake toolchain
e as APIs de GPU/controle/rede. Não existe XEX pronto neste ZIP.

## O que falta para chamar de versão final
Renderização completa de texto e teclado; navegação com detecção de borda; TLS/HTTPS com validação
de certificado; parser JSON; chamadas aos endpoints; persistência/sincronização no console;
testes no Xbox 360 RGH/JTAG e compilação real do XEX.
