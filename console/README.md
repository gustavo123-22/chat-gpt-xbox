# Cliente Xbox 360 — XSDK

O alvo `chat_gpt` cria `chat_gpt.xex` com o XSDK e link estático para a biblioteca SDK, libcurl com backend Mbed TLS e cJSON. O XEX2 gerado destina-se a consoles que executam homebrew não assinado; não é um pacote para Xbox retail bloqueado.

## Requisitos

- XSDK e toolchain GCC para `powerpc-xsdk-elf`, instalados e compilados conforme o [guia do XSDK](https://github.com/xenosworks/xsdk/blob/main/docs/GETTING_STARTED.md). O arquivo `build/libxsdk.a` do SDK deve existir.
- CMake, Make, Git, Python 3, um compilador C host para a configuração e espaço para compilar as dependências.
- Fontes fixas usadas para gerar o cliente:
  - [mbedtls-xenon](https://github.com/xenosworks/mbedtls-xenon), commit `591b04adbec4bc5582649601f4407506a610162b` (submódulos inicializados no commit travado pelo repositório; o framework Mbed TLS usado foi `dde0c4a0e448a0552f18817dcea633bb851fd288`).
  - [curl-xenon](https://github.com/xenosworks/curl-xenon), commit `a6b70bd06820e1c625f47fe0e592e08c5daaa6b4`.
  - cJSON v1.7.19 já está vendorizado em `third_party/cjson/`.

## Obter as dependências de TLS/HTTP

A partir da raiz do repositório:

```sh
mkdir -p deps

git clone https://github.com/xenosworks/mbedtls-xenon.git deps/mbedtls
git -C deps/mbedtls checkout 591b04adbec4bc5582649601f4407506a610162b
git -C deps/mbedtls submodule update --init --recursive

git clone https://github.com/xenosworks/curl-xenon.git deps/curl
git -C deps/curl checkout a6b70bd06820e1c625f47fe0e592e08c5daaa6b4
```

## Configurar e compilar

Defina `XSDK_ROOT` para a pasta do SDK e `XSDK_TOOLCHAIN` para a raiz da toolchain GCC. O exemplo pressupõe que as fontes acima foram baixadas em `deps/`:

```sh
export XSDK_ROOT=/caminho/para/xsdk
export XSDK_TOOLCHAIN=/caminho/para/xsdk-gcc

cmake -S console -B build/console \
  -DCMAKE_TOOLCHAIN_FILE="$XSDK_ROOT/cmake/xsdk.cmake" \
  -DXSDK_TOOLCHAIN="$XSDK_TOOLCHAIN" \
  -DMBEDTLS_XENON_DIR="$PWD/deps/mbedtls" \
  -DCURL_XENON_DIR="$PWD/deps/curl" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build/console --target chat_gpt -j2
```

O alvo produz `build/console/chat_gpt` (ELF PowerPC estático intermediário) e `build/console/chat_gpt.xex` (XEX2). Copie o segundo para `deploy/chat_gpt.xex` para o pacote de distribuição. A tarefa de build também executa o scanner de instruções do XSDK; isso não substitui teste no console. O XEX criado no build de referência foi reconhecido pelo `file` como executável Microsoft Xbox 360.

## Configuração no console

Crie `chatgpt.conf` no diretório `game:/` do título, seguindo `../deploy/chatgpt.conf.example`:

```ini
backend_url=https://seu-backend.example
app_token=SUBSTITUA_PELO_APP_TOKEN_DO_SERVIDOR
ca_file=game:/cacert.pem
```

`app_token` é o valor do `APP_TOKEN` do servidor, não a chave OpenAI. O arquivo `cacert.pem` deve estar acessível no caminho informado. O bundle usado para `deploy/cacert.pem` veio da distribuição Mozilla incluída com mbedtls-xenon; sua licença/atribuição está junto das dependências upstream. Configure o relógio do console para que a validação temporal dos certificados possa funcionar.

O cliente exige URL `https://`, valida o certificado e o hostname, não segue redirecionamentos, não usa proxy do ambiente e usa timeouts de 10 s para conexão e 30 s para a requisição. `client_init()` apenas lê a configuração e inicializa libcurl; o acesso à rede ocorre em `client_send()`. A interface atual envia de forma síncrona.
