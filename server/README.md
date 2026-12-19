# Backend
Instale Python 3.11+, depois `pip install -r requirements.txt`.
Configure `OPENAI_API_KEY`, `APP_TOKEN`, `OPENAI_MODEL` no ambiente do servidor.
Inicie com `uvicorn app:app --host 0.0.0.0 --port 8000`.
Endpoints: `GET /health`, `GET/POST /v1/conversations`, `GET/POST /v1/conversations/{id}/messages`,
`GET/POST /v1/projects`. Todas as rotas `/v1/*` exigem `Authorization: Bearer <APP_TOKEN>`.
Em produção, use HTTPS e autenticação individual por usuário. SQLite é adequado apenas para teste.
