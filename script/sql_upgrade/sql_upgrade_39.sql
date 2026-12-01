-- user_version: 40

PRAGMA legacy_alter_table = ON;

DROP TABLE IF EXISTS "seedance2_ai_category_backup";

CREATE TABLE "seedance2_ai_category_backup" (
    "id"            INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL,
    "uuid_id"       BLOB    NOT NULL UNIQUE,
    "name"          TEXT    NOT NULL,
    "description"   TEXT    NOT NULL,
    "type"          TEXT    NOT NULL,
    "subproject_id" BLOB    NOT NULL,
    "parent_id"     BLOB,
    "order"         INTEGER NOT NULL DEFAULT (0),
    CONSTRAINT fk_seedance2_ai_category_subproject_id_to_seedance2_subproject_uuid_id
        FOREIGN KEY ("subproject_id") REFERENCES "seedance2_subproject" ("uuid_id") ON DELETE CASCADE ON UPDATE NO ACTION,
    CONSTRAINT fk_seedance2_ai_category_parent_id_to_seedance2_ai_category_uuid_id
        FOREIGN KEY ("parent_id") REFERENCES "seedance2_ai_category" ("uuid_id") ON DELETE RESTRICT ON UPDATE NO ACTION
);

INSERT INTO "seedance2_ai_category_backup" ("id", "uuid_id", "name", "description", "type", "subproject_id")
SELECT "id", "uuid_id", "name", "description", "type", "subproject_id" FROM "seedance2_ai_category";

DROP TABLE "seedance2_ai_category";

ALTER TABLE "seedance2_ai_category_backup" RENAME TO "seedance2_ai_category";

CREATE INDEX IF NOT EXISTS "idx_seedance2_ai_category_subproject_id"
    ON "seedance2_ai_category" ("subproject_id");

CREATE INDEX IF NOT EXISTS "idx_seedance2_ai_category_parent_id"
    ON "seedance2_ai_category" ("parent_id");

CREATE UNIQUE INDEX IF NOT EXISTS "idx_seedance2_ai_category_uuid_id"
    ON "seedance2_ai_category" ("uuid_id");

PRAGMA legacy_alter_table = OFF;
