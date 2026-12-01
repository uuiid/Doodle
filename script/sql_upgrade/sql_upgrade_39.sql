-- user_version: 40

UPDATE "seedance2_ai_generate_entity"
SET "ai_category_id" = NULL
WHERE "ai_category_id" IS NOT NULL
  AND "ai_category_id" <> x'';

DELETE FROM "seedance2_ai_generate_entity"
WHERE "ai_category_id" IS NOT NULL
  AND "ai_category_id" NOT IN (SELECT "uuid_id" FROM "seedance2_ai_category");

PRAGMA legacy_alter_table = ON;

DROP TABLE IF EXISTS "seedance2_ai_category_backup";

CREATE TABLE "seedance2_ai_category_backup" (
    "id"            INTEGER PRIMARY KEY AUTOINCREMENT,
    "uuid_id"       BLOB    NOT NULL UNIQUE,
    "name"          TEXT    NOT NULL,
    "description"   TEXT,
    "type"          TEXT    NOT NULL,
    "subproject_id" BLOB    NOT NULL,
    "parent_id"     BLOB,
    "order"         INTEGER,
    CONSTRAINT fk_seedance2_ai_category_subproject_id_to_seedance2_subproject_uuid_id
        FOREIGN KEY ("subproject_id") REFERENCES "seedance2_subproject" ("uuid_id") ON DELETE CASCADE ON UPDATE NO ACTION,
    CONSTRAINT fk_seedance2_ai_category_parent_id_to_seedance2_ai_category_uuid_id
        FOREIGN KEY ("parent_id") REFERENCES "seedance2_ai_category" ("uuid_id") ON DELETE RESTRICT ON UPDATE NO ACTION
);

DROP TABLE "seedance2_ai_category";

ALTER TABLE "seedance2_ai_category_backup" RENAME TO "seedance2_ai_category";

PRAGMA legacy_alter_table = OFF;
