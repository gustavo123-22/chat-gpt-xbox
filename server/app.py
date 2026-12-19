import os, sqlite3, uuid
from datetime import datetime, timezone
from contextlib import contextmanager
from fastapi import FastAPI, Header, HTTPException
from pydantic import BaseModel, Field
from openai import OpenAI

DB = os.getenv("DATABASE_PATH", "./chatgpt_xbox.db")
TOKEN = os.getenv("APP_TOKEN", "")
MODEL = os.getenv("OPENAI_MODEL", "gpt-4.1-mini")
client = OpenAI(api_key=os.getenv("OPENAI_API_KEY")) if os.getenv("OPENAI_API_KEY") else None
app = FastAPI(title="Chat GPT Xbox Backend")

@contextmanager
def database():
    c = sqlite3.connect(DB)
    c.row_factory = sqlite3.Row
    try:
        yield c
        c.commit()
    finally:
        c.close()

def stamp():
    return datetime.now(timezone.utc).isoformat()

def initialize():
    with database() as c:
        c.execute("CREATE TABLE IF NOT EXISTS conversations(id TEXT PRIMARY KEY,title TEXT,created_at TEXT)")
        c.execute("CREATE TABLE IF NOT EXISTS messages(id TEXT PRIMARY KEY,conversation_id TEXT,role TEXT,content TEXT,created_at TEXT)")
        c.execute("CREATE TABLE IF NOT EXISTS projects(id TEXT PRIMARY KEY,name TEXT,created_at TEXT)")
initialize()

def require_auth(value):
    if not TOKEN:
        raise HTTPException(503, "APP_TOKEN não configurado no servidor")
    if value != "Bearer " + TOKEN:
        raise HTTPException(401, "Não autorizado")

class ConversationIn(BaseModel):
    title: str = Field(default="Nova conversa", max_length=100)
class ProjectIn(BaseModel):
    name: str = Field(min_length=1, max_length=80)
class MessageIn(BaseModel):
    message: str = Field(min_length=1, max_length=12000)

@app.get("/health")
def health():
    return {"ok": True}

@app.get("/v1/conversations")
def conversations(authorization: str | None = Header(default=None)):
    require_auth(authorization)
    with database() as c:
        rows = c.execute("SELECT id,title,created_at FROM conversations ORDER BY created_at DESC").fetchall()
    return [dict(r) for r in rows]

@app.post("/v1/conversations")
def create_conversation(body: ConversationIn, authorization: str | None = Header(default=None)):
    require_auth(authorization)
    cid = str(uuid.uuid4())
    with database() as c:
        c.execute("INSERT INTO conversations VALUES(?,?,?)", (cid, body.title, stamp()))
    return {"id": cid, "title": body.title}

@app.get("/v1/conversations/{cid}/messages")
def get_messages(cid: str, authorization: str | None = Header(default=None)):
    require_auth(authorization)
    with database() as c:
        rows = c.execute("SELECT role,content,created_at FROM messages WHERE conversation_id=? ORDER BY created_at", (cid,)).fetchall()
    return [dict(r) for r in rows]

@app.post("/v1/conversations/{cid}/messages")
def send_message(cid: str, body: MessageIn, authorization: str | None = Header(default=None)):
    require_auth(authorization)
    if client is None:
        raise HTTPException(503, "OPENAI_API_KEY não configurada no servidor")
    with database() as c:
        exists = c.execute("SELECT id FROM conversations WHERE id=?", (cid,)).fetchone()
        if not exists:
            raise HTTPException(404, "Conversa não encontrada")
        history = c.execute("SELECT role,content FROM messages WHERE conversation_id=? ORDER BY created_at DESC LIMIT 20", (cid,)).fetchall()
        history = list(reversed(history))
        c.execute("INSERT INTO messages VALUES(?,?,?,?,?)", (str(uuid.uuid4()), cid, "user", body.message, stamp()))
    try:
        result = client.responses.create(
            model=MODEL,
            input=[{"role": r["role"], "content": r["content"]} for r in history] +
                  [{"role": "user", "content": body.message}]
        )
        answer = result.output_text
    except Exception:
        raise HTTPException(502, "Falha ao consultar o serviço de IA")
    with database() as c:
        c.execute("INSERT INTO messages VALUES(?,?,?,?,?)", (str(uuid.uuid4()), cid, "assistant", answer, stamp()))
    return {"conversation_id": cid, "reply": answer}

@app.get("/v1/projects")
def projects(authorization: str | None = Header(default=None)):
    require_auth(authorization)
    with database() as c:
        rows = c.execute("SELECT id,name,created_at FROM projects ORDER BY created_at DESC").fetchall()
    return [dict(r) for r in rows]

@app.post("/v1/projects")
def create_project(body: ProjectIn, authorization: str | None = Header(default=None)):
    require_auth(authorization)
    pid = str(uuid.uuid4())
    with database() as c:
        c.execute("INSERT INTO projects VALUES(?,?,?)", (pid, body.name, stamp()))
    return {"id": pid, "name": body.name}
