-- user_version: 42

CREATE TABLE "ai_session" (
    "id"            INTEGER PRIMARY KEY AUTOINCREMENT,
    "uuid_id"       BLOB    NOT NULL UNIQUE,
    "entity_id"     BLOB    NOT NULL,
    "title"         TEXT,
    "created_by"    BLOB,
    "created_at"    TEXT,
    CONSTRAINT fk_ai_session_entity_id_to_entity_uuid_id
        FOREIGN KEY ("entity_id") REFERENCES "entity" ("uuid_id") ON DELETE CASCADE ON UPDATE NO ACTION,
    CONSTRAINT fk_ai_session_created_by_to_person_uuid_id
        FOREIGN KEY ("created_by") REFERENCES "person" ("uuid_id") ON DELETE SET NULL ON UPDATE NO ACTION
);

CREATE INDEX idx_ai_session_entity_id_index ON "ai_session" ("entity_id");
