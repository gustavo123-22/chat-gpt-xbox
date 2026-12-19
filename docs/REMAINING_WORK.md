# Trabalho restante antes de chamar de versão final

A interface, o cliente HTTPS, o parser JSON e a compilação XEX2 já existem. Os pontos abaixo continuam em aberto:

1. Testar o XEX em Xbox 360 real compatível com homebrew e validar inicialização, desenho 720p, controle e saída.
2. Validar uma sessão completa contra backend HTTPS implantado, incluindo certificado, relógio do console, token, limites de resposta e falhas de rede.
3. Testar o build e o comportamento em uma segunda instalação limpa do XSDK/toolchain; o build local de referência foi bem-sucedido, mas o scanner XSDK indicou instruções que o Xenia ignora em código de curl/Mbed TLS.
4. Tornar a rede assíncrona ou apresentar progresso/cancelamento para a interface não ficar bloqueada durante até 30 segundos.
5. Melhorar o teclado para entrada em português (acentos, pontuação e composição de texto) e a apresentação/navegação de respostas longas.
6. Persistir a conversa ativa após reinício do jogo e acrescentar fluxo de criação/seleção de conversas e projetos; a interface atual mantém uma conversa em memória durante a execução.
7. Avaliar rotação/expiração de tokens por dispositivo. O token compartilhado em `chatgpt.conf` pode ser extraído do armazenamento do console.
8. Fazer revisão de segurança e operação do backend antes de exposição pública, incluindo proteção por usuário, limitação de requisições, backups e implantação do banco adequada ao uso.

## Validações já realizadas

- Configuração CMake com XSDK, curl-xenon e mbedtls-xenon.
- Compilação PowerPC estática, empacotamento XEX2 e reconhecimento do artefato como executável Xbox 360.
- Oito testes unitários do backend com banco temporário e cliente OpenAI simulado; sem chamadas externas.
