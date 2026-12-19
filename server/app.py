import hmac
import os
import sqlite3
import uuid
from contextlib import contextmanager
from datetime import datetime, timezone

from fastapi import FastAPI, Header, HTTPException
from openai import OpenAI
from pydantic import BaseModel, Field, field_validator

DB = os.getenv("DATABASE_PATH", "./chatgpt_xbox.db")
TOKEN = os.getenv("APP_TOKEN", "")
MODEL = os.getenv("OPENAI_MODEL", "gpt-4.1-mini")
client = OpenAI(api_key=os.getenv("OPENAI_API_KEY")) if os.getenv("OPENAI_API_KEY") else None
app = FastAPI(title="Chat GPT Xbox Backend")


@contextmanager
def database():
    connection = sqlite3.connect(DB, timeout=5)
    connection.row_factory = sqlite3.Row
    try:
        yield connection
        connection.commit()
    except BaseException:
        connection.rollback()
        raise
    finally:
        connection.close()


def stamp():
    return datetime.now(timezone.utc).isoformat()


def initialize():
    with database() as connection:
        connection.execute(
            "CREATE TABLE IF NOT EXISTS conversations(id TEXT PRIMARY KEY,title TEXT,created_at TEXT)"
        )
        connection.execute(
            "CREATE TABLE IF NOT EXISTS messages(id TEXT PRIMARY KEY,conversation_id TEXT,role TEXT,content TEXT,created_at TEXT)"
        )
        connection.execute(
            "CREATE TABLE IF NOT EXISTS projects(id TEXT PRIMARY KEY,name TEXT,created_at TEXT)"
        )


initialize()


def require_auth(value):
    if not TOKEN:
        raise HTTPException(503, "APP_TOKEN não configurado no servidor")
    expected = f"Bearer {TOKEN}".encode("utf-8")
    candidate = (value or "").encode("utf-8")
    if not hmac.compare_digest(candidate, expected):
        raise HTTPException(401, "Não autorizado")


class ConversationIn(BaseModel):
    title: str = Field(default="Nova conversa", max_length=100)

    @field_validator("title")
    @classmethod
    def title_must_not_be_blank(cls, value):
        value = value.strip()
        if not value:
            raise ValueError("O título não pode ficar vazio")
        return value


class ProjectIn(BaseModel):
    name: str = Field(min_length=1, max_length=80)

    @field_validator("name")
    @classmethod
    def name_must_not_be_blank(cls, value):
        value = value.strip()
        if not value:
            raise ValueError("O nome não pode ficar vazio")
        return value


class MessageIn(BaseModel):
    message: str = Field(min_length=1, max_length=12000)

    @field_validator("message")
    @classmethod
    def message_must_not_be_blank(cls, value):
        if not value.strip():
            raise ValueError("A mensagem não pode ficar vazia")
        return value


@app.get("/health")
def health():
    return {"ok": True}


@app.get("/v1/conversations")
def conversations(authorization: str | None = Header(default=None)):
    require_auth(authorization)
    with database() as connection:
        rows = connection.execute(
            "SELECT id,title,created_at FROM conversations ORDER BY created_at DESC"
        ).fetchall()
    return [dict(row) for row in rows]


@app.post("/v1/conversations")
def create_conversation(body: ConversationIn, authorization: str | None = Header(default=None)):
    require_auth(authorization)
    conversation_id = str(uuid.uuid4())
    with database() as connection:
        connection.execute(
            "INSERT INTO conversations VALUES(?,?,?)",
            (conversation_id, body.title, stamp()),
        )
    return {"id": conversation_id, "title": body.title}


@app.get("/v1/conversations/{cid}/messages")
def get_messages(cid: str, authorization: str | None = Header(default=None)):
    require_auth(authorization)
    with database() as connection:
        rows = connection.execute(
            "SELECT role,content,created_at FROM messages "
            "WHERE conversation_id=? ORDER BY created_at,rowid",
            (cid,),
        ).fetchall()
    return [dict(row) for row in rows]


@app.post("/v1/conversations/{cid}/messages")
def send_message(cid: str, body: MessageIn, authorization: str | None = Header(default=None)):
    require_auth(authorization)
    if client is None:
        raise HTTPException(503, "OPENAI_API_KEY não configurada no servidor")

    with database() as connection:
        exists = connection.execute(
            "SELECT id FROM conversations WHERE id=?", (cid,)
        ).fetchone()
        if not exists:
            raise HTTPException(404, "Conversa não encontrada")
        history = connection.execute(
            "SELECT role,content FROM messages WHERE conversation_id=? "
            "ORDER BY created_at DESC,rowid DESC LIMIT 20",
            (cid,),
        ).fetchall()

    history = list(reversed(history))
    try:
        result = client.responses.create(
            model=MODEL,
            input=[{"role": row["role"], "content": row["content"]} for row in history]
            + [{"role": "user", "content": body.message}],
        )
        answer = result.output_text
        if not isinstance(answer, str) or not answer.strip():
            raise ValueError("O serviço de IA retornou uma resposta vazia")
    except Exception:
        raise HTTPException(502, "Falha ao consultar o serviço de IA") from None

    with database() as connection:
        connection.execute(
            "INSERT INTO messages VALUES(?,?,?,?,?)",
            (str(uuid.uuid4()), cid, "user", body.message, stamp()),
        )
        connection.execute(
            "INSERT INTO messages VALUES(?,?,?,?,?)",
            (str(uuid.uuid4()), cid, "assistant", answer, stamp()),
        )
    return {"conversation_id": cid, "reply": answer}


@app.get("/v1/projects")
def projects(authorization: str | None = Header(default=None)):
    require_auth(authorization)
    with database() as connection:
        rows = connection.execute(
            "SELECT id,name,created_at FROM projects ORDER BY created_at DESC"
        ).fetchall()
    return [dict(row) for row in rows]


@app.post("/v1/projects")
def create_project(body: ProjectIn, authorization: str | None = Header(default=None)):
    require_auth(authorization)
    project_id = str(uuid.uuid4())
    with database() as connection:
        connection.execute(
            "INSERT INTO projects VALUES(?,?,?)", (project_id, body.name, stamp())
        )
    return {"id": project_id, "name": body.name}
