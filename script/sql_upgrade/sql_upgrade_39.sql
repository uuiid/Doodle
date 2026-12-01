-- user_version: 40

CREATE TEMP TABLE "tmp_drop_entity_uuid" AS
SELECT "uuid_id" FROM "seedance2_ai_generate_entity"
WHERE "ai_category_id" IS NOT NULL
  AND "ai_category_id" <> x''
  AND "ai_category_id" IN (SELECT "uuid_id" FROM "seedance2_ai_category");

CREATE TEMP TABLE "tmp_drop_preview_uuid" AS
SELECT "preview_file" AS "uuid_id" FROM "seedance2_ai_entity_reference_preview"
WHERE "ai_generate_entity_id" IN (SELECT "uuid_id" FROM "tmp_drop_entity_uuid");

INSERT INTO "tmp_drop_preview_uuid" ("uuid_id")
SELECT "preview_file" FROM "seedance2_ai_generate_entity"
WHERE "uuid_id" IN (SELECT "uuid_id" FROM "tmp_drop_entity_uuid")
  AND "preview_file" IS NOT NULL
  AND "preview_file" <> x'';

INSERT INTO "tmp_drop_preview_uuid" ("uuid_id")
SELECT "preview_file" FROM "seedance2_task_2"
WHERE "ai_generate_entity_id" IN (SELECT "uuid_id" FROM "tmp_drop_entity_uuid")
  AND "preview_file" IS NOT NULL
  AND "preview_file" <> x'';

DELETE FROM "tmp_drop_preview_uuid"
WHERE "uuid_id" IS NULL
   OR "uuid_id" = x''
   OR "uuid_id" NOT IN (SELECT "uuid_id" FROM "seedance2_ai_preview_file");

DELETE FROM "tmp_drop_preview_uuid"
WHERE "uuid_id" IN (
    SELECT "preview_file" FROM "seedance2_ai_generate_entity"
    WHERE "uuid_id" NOT IN (SELECT "uuid_id" FROM "tmp_drop_entity_uuid")
      AND "preview_file" IS NOT NULL
)
   OR "uuid_id" IN (
    SELECT "preview_file" FROM "seedance2_task_2"
    WHERE "ai_generate_entity_id" IS NOT NULL
      AND "ai_generate_entity_id" NOT IN (SELECT "uuid_id" FROM "tmp_drop_entity_uuid")
      AND "preview_file" IS NOT NULL
)
   OR "uuid_id" IN (
    SELECT "preview_file" FROM "seedance2_ai_entity_reference_preview"
    WHERE "ai_generate_entity_id" IS NOT NULL
      AND "ai_generate_entity_id" NOT IN (SELECT "uuid_id" FROM "tmp_drop_entity_uuid")
);

DELETE FROM "seedance2_ai_generate_entity_sub_task"
WHERE "ai_generate_entity_id" IN (SELECT "uuid_id" FROM "tmp_drop_entity_uuid");

DELETE FROM "seedance2_ai_entity_reference_preview"
WHERE "ai_generate_entity_id" IN (SELECT "uuid_id" FROM "tmp_drop_entity_uuid");

DELETE FROM "seedance2_ai_generate_entity"
WHERE "uuid_id" IN (SELECT "uuid_id" FROM "tmp_drop_entity_uuid");

DELETE FROM "seedance2_ai_preview_file"
WHERE "uuid_id" IN (SELECT "uuid_id" FROM "tmp_drop_preview_uuid");

UPDATE "seedance2_ai_generate_entity"
SET "ai_category_id" = NULL
WHERE "ai_category_id" IS NOT NULL
  AND "ai_category_id" <> x'';

DELETE FROM "seedance2_ai_generate_entity"
WHERE "ai_category_id" IS NOT NULL
  AND "ai_category_id" NOT IN (SELECT "uuid_id" FROM "seedance2_ai_category");

DROP TABLE "tmp_drop_preview_uuid";
DROP TABLE "tmp_drop_entity_uuid";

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
