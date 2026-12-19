import os
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock


TESTS_DIR = Path(__file__).resolve().parent
SERVER_DIR = TESTS_DIR.parent
BOOTSTRAP_DB = TESTS_DIR / ".bootstrap.sqlite3"
os.environ["DATABASE_PATH"] = str(BOOTSTRAP_DB)
os.environ["APP_TOKEN"] = "unit-test-token"
# Ensure importing the app cannot initialize a real API client from the environment.
os.environ.pop("OPENAI_API_KEY", None)
sys.path.insert(0, str(SERVER_DIR))

import app as backend  # noqa: E402
from fastapi import HTTPException  # noqa: E402
from pydantic import ValidationError  # noqa: E402

BOOTSTRAP_DB.unlink(missing_ok=True)
backend.client = None


class BackendTests(unittest.TestCase):
    def setUp(self):
        self.tempdir = tempfile.TemporaryDirectory(prefix=".test-db-", dir=TESTS_DIR)
        backend.DB = str(Path(self.tempdir.name) / "backend.sqlite3")
        backend.TOKEN = "unit-test-token"
        backend.client = None
        backend.initialize()
        self.authorization = "Bearer unit-test-token"

    def tearDown(self):
        backend.client = None
        self.tempdir.cleanup()

    def create_conversation(self):
        return backend.create_conversation(
            backend.ConversationIn(), self.authorization
        )["id"]

    def assert_http_error(self, status_code, function, *args):
        with self.assertRaises(HTTPException) as caught:
            function(*args)
        self.assertEqual(caught.exception.status_code, status_code)

    def test_auth_uses_exact_bearer_value_and_handles_unicode_safely(self):
        backend.require_auth(self.authorization)
        for value in (None, "Bearer wrong", "bearer unit-test-token", "Bearer ü"):
            with self.subTest(value=value):
                self.assert_http_error(401, backend.require_auth, value)

    def test_missing_server_token_returns_service_unavailable(self):
        backend.TOKEN = ""
        self.assert_http_error(503, backend.require_auth, self.authorization)

    def test_create_and_list_conversations_and_projects(self):
        conversation = backend.create_conversation(
            backend.ConversationIn(title="  Planejamento  "), self.authorization
        )
        self.assertEqual(conversation["title"], "Planejamento")
        self.assertEqual(backend.conversations(self.authorization)[0]["id"], conversation["id"])

        project = backend.create_project(
            backend.ProjectIn(name="  Projeto A  "), self.authorization
        )
        self.assertEqual(project["name"], "Projeto A")
        self.assertEqual(backend.projects(self.authorization)[0]["id"], project["id"])

    def test_blank_inputs_are_rejected(self):
        for model, field in (
            (backend.ConversationIn, "title"),
            (backend.ProjectIn, "name"),
            (backend.MessageIn, "message"),
        ):
            with self.subTest(model=model.__name__):
                with self.assertRaises(ValidationError):
                    model(**{field: "   "})

    def test_successful_chat_persists_user_and_assistant_messages(self):
        conversation_id = self.create_conversation()
        fake_client = Mock()
        fake_client.responses.create.return_value = SimpleNamespace(output_text="Hello")
        backend.client = fake_client

        response = backend.send_message(
            conversation_id, backend.MessageIn(message="Hi"), self.authorization
        )

        self.assertEqual(response, {"conversation_id": conversation_id, "reply": "Hello"})
        self.assertEqual(
            [(row["role"], row["content"]) for row in backend.get_messages(conversation_id, self.authorization)],
            [("user", "Hi"), ("assistant", "Hello")],
        )
        fake_client.responses.create.assert_called_once_with(
            model=backend.MODEL,
            input=[{"role": "user", "content": "Hi"}],
        )

    def test_failed_provider_call_does_not_leave_an_orphan_user_message(self):
        conversation_id = self.create_conversation()
        fake_client = Mock()
        fake_client.responses.create.side_effect = RuntimeError("private provider detail")
        backend.client = fake_client

        self.assert_http_error(
            502,
            backend.send_message,
            conversation_id,
            backend.MessageIn(message="Hi"),
            self.authorization,
        )
        self.assertEqual(backend.get_messages(conversation_id, self.authorization), [])

    def test_empty_provider_reply_is_rejected_without_persisting_state(self):
        conversation_id = self.create_conversation()
        fake_client = Mock()
        fake_client.responses.create.return_value = SimpleNamespace(output_text="  ")
        backend.client = fake_client

        self.assert_http_error(
            502,
            backend.send_message,
            conversation_id,
            backend.MessageIn(message="Hi"),
            self.authorization,
        )
        self.assertEqual(backend.get_messages(conversation_id, self.authorization), [])

    def test_missing_provider_key_and_unknown_conversation_are_handled(self):
        self.assert_http_error(
            503,
            backend.send_message,
            "missing",
            backend.MessageIn(message="Hi"),
            self.authorization,
        )
        backend.client = Mock()
        self.assert_http_error(
            404,
            backend.send_message,
            "missing",
            backend.MessageIn(message="Hi"),
            self.authorization,
        )
        backend.client.responses.create.assert_not_called()


if __name__ == "__main__":
    unittest.main()
