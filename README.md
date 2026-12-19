# Chat GPT Xbox 360 — cliente conectado (homebrew)

Cliente em C para Xbox 360, com interface 720p baseada no XSDK, teclado virtual controlado por gamepad e comunicação HTTPS com um backend FastAPI. O repositório inclui o código do cliente e do servidor; o build produz um executável XEX2 para console que aceita homebrew não assinado.

## Estado do projeto

- XEX2 compilado com a toolchain PowerPC/XSDK: `deploy/chat_gpt.xex`.
- O XEX é estático e foi reconhecido como executável Xbox 360. Ele **não foi executado em hardware**; teste real em Xbox 360 RGH/JTAG ainda é necessário.
- O verificador do XSDK identificou 15 instruções que o Xenia pode ignorar em rotinas de curl/Mbed TLS. O relatório diz que os resultados do Xenia nessas rotinas são pouco confiáveis; não há alegação de compatibilidade validada com emulador.
- O app lê `chatgpt.conf` do diretório `game:/` (ou do diretório de execução como fallback). O carregamento da configuração não testa a rede; a conexão acontece ao enviar uma mensagem.
- O envio é síncrono e pode deixar a interface aguardando até 30 segundos. O teclado virtual permite letras sem acento, números, espaço e hífen.

O XEX não contém chave OpenAI. Ele usa um `APP_TOKEN` compartilhado para autenticar no backend; a chave `OPENAI_API_KEY` fica exclusivamente no servidor. O token pode ser extraído de um arquivo de configuração no console, então use um token dedicado, limite sua exposição e troque-o se vazar. As rotas de produção devem ser servidas somente por HTTPS com certificado confiável.

## Estrutura

- `console/`: aplicação XSDK, transporte HTTPS com libcurl/Mbed TLS, parser cJSON e licença do cJSON.
- `server/`: API FastAPI, SQLite e integração com OpenAI Responses API.
- `deploy/`: XEX compilado, bundle PEM de CAs e modelo de configuração sem credenciais reais.
- `docs/REMAINING_WORK.md`: itens ainda necessários para uma versão testada em console.

## Backend

Veja [`server/README.md`](server/README.md). Configure `APP_TOKEN` e `OPENAI_API_KEY` no ambiente do servidor. Nunca coloque a chave OpenAI no arquivo do console, no GitHub ou no XEX. Em produção, termine TLS com certificado válido; o cliente recusa URLs HTTP e valida certificado e nome do host.

O servidor usa `APP_TOKEN` como token Bearer compartilhado e não implementa contas ou autorização individual. Restrinja o backend, use um token longo e não exponha banco, segredos ou logs publicamente.

## Configurar e executar no console

1. Copie `deploy/chat_gpt.xex`, `deploy/cacert.pem` e uma cópia de `deploy/chatgpt.conf.example` para o diretório `game:/` do título.
2. Renomeie a cópia para `chatgpt.conf` e edite `backend_url` para a base HTTPS do seu backend e `app_token` para o mesmo valor de `APP_TOKEN` do servidor. Mantenha `ca_file=game:/cacert.pem` se o bundle permanecer nessa pasta.
3. Execute `chat_gpt.xex` em um Xbox 360 configurado para homebrew não assinado (por exemplo, RGH/JTAG), com conectividade de rede e relógio do console corretos.
4. Use o direcional para navegar, A para selecionar, B para apagar, X ou a tecla ENVIAR para enviar, Y para alternar maiúsculas/minúsculas e Back para sair. O app só confirma conectividade após uma requisição bem-sucedida.

O arquivo de configuração contém o token compartilhado em texto simples. Não o publique, não o inclua em issue/print público e prefira um token dedicado que possa ser revogado.

## Compilar

Consulte [`console/README.md`](console/README.md) para os commits fixos de curl-xenon e mbedtls-xenon, pré-requisitos do XSDK e os comandos de build. O cJSON 1.7.19 e sua licença já estão em `console/third_party/cjson/`. O XSDK, a toolchain PowerPC e as fontes das demais dependências não são redistribuídos neste repositório.

## Testes

Os oito testes unitários do backend podem ser executados sem chamadas externas a um provedor de IA:

```sh
cd server
python -m unittest discover -s tests -v
```

A compilação cruzada do XEX foi concluída localmente. A interface, a rede em Xbox real, o certificado no ambiente do usuário e o backend implantado ainda requerem teste de ponta a ponta.
