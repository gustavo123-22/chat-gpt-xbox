# Backend

Requer Python 3.11+. Para instalar as dependências sem alterar o Python global, crie e ative um ambiente virtual dentro da pasta `server/` e instale com `python -m pip install -r requirements.txt`.

Configure `APP_TOKEN` e `OPENAI_API_KEY` no ambiente do processo; `OPENAI_MODEL` é opcional e usa `gpt-4.1-mini` por padrão. Gere um token aleatório forte (por exemplo, pelo menos 32 bytes aleatórios) e mantenha-o fora do repositório, de logs e de URLs. Sem `APP_TOKEN`, as rotas `/v1/*` recusam requisições. Sem `OPENAI_API_KEY`, operações de chat respondem com HTTP 503; as demais rotas continuam disponíveis.

O banco padrão continua sendo SQLite, criado como `./chatgpt_xbox.db` relativo ao diretório de execução. Para escolher outro caminho, defina `DATABASE_PATH`. Restrinja permissões do arquivo e do diretório que o contém ao usuário do serviço; inclua o banco em backups protegidos e não o exponha por um servidor de arquivos.

## Execução e TLS

Para desenvolvimento local, execute a partir desta pasta e escute apenas em loopback:

```sh
uvicorn app:app --host 127.0.0.1 --port 8000
```

Em produção, não exponha Uvicorn em HTTP diretamente à Internet. Termine TLS em um proxy reverso confiável (por exemplo, Caddy ou Nginx) com certificado válido e encaminhe para Uvicorn em loopback ou numa rede privada/firewall restrito. Alternativamente, configure TLS no próprio Uvicorn com certificado e chave protegidos (`--ssl-certfile` e `--ssl-keyfile`). Não confie em cabeçalhos de proxy encaminhados por clientes não confiáveis; aceite-os apenas do proxy controlado. Use HTTPS em todo o caminho entre cliente e serviço e nunca desative a validação de certificados.

## Endpoints

- `GET /health` — verificação simples de disponibilidade; não inclui dados sensíveis.
- `GET/POST /v1/conversations`
- `GET/POST /v1/conversations/{id}/messages`
- `GET/POST /v1/projects`

Todas as rotas `/v1/*` exigem `Authorization: Bearer <APP_TOKEN>`. Este token compartilhado não substitui autenticação/autorização individual por usuário; não use o serviço como multiusuário sem acrescentá-las. SQLite é adequado para desenvolvimento e instalações pequenas de instância única; considere um banco apropriado antes de escalar para múltiplos processos ou alta concorrência.

## Testes locais

Com as dependências do backend instaladas, execute `python -m unittest discover -s tests` a partir da pasta `server/`. Os testes usam um banco temporário dentro de `server/tests/` e substituem o cliente de IA por mocks; não fazem chamadas externas.
