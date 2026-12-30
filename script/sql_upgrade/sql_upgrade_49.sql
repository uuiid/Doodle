-- user_version: 50

CREATE TEMP TABLE "tmp_episode_entity_remap" AS
SELECT
    e."uuid_id" AS "episode_uuid",
    e."entity_id" AS "old_entity_uuid",
    (
        SELECT en."parent_id"
        FROM "seedance2_ai_generate_entity" AS g
        JOIN "entity" AS en ON en."uuid" = g."entity_id"
        WHERE g."ai_episode_id" = e."uuid_id"
          AND en."parent_id" IS NOT NULL
          AND en."parent_id" <> e."entity_id"
        GROUP BY en."parent_id"
        ORDER BY COUNT(*) DESC
        LIMIT 1
    ) AS "new_entity_uuid"
FROM "seedance2_ai_episode" AS e
WHERE EXISTS (
    SELECT 1
    FROM "seedance2_ai_generate_entity" AS g
    JOIN "entity" AS en ON en."uuid" = g."entity_id"
    WHERE g."ai_episode_id" = e."uuid_id"
      AND en."parent_id" IS NOT NULL
      AND en."parent_id" <> e."entity_id"
);

UPDATE "seedance2_ai_episode"
SET "entity_id" = (
    SELECT r."new_entity_uuid"
    FROM "tmp_episode_entity_remap" AS r
    WHERE r."episode_uuid" = "seedance2_ai_episode"."uuid_id"
)
WHERE "uuid_id" IN (SELECT "episode_uuid" FROM "tmp_episode_entity_remap");

CREATE TEMP TABLE "tmp_episode_child_merge" AS
SELECT
    c."uuid" AS "child_uuid",
    (
        SELECT e2."uuid"
        FROM "entity" AS e2
        WHERE e2."parent_id" = r."new_entity_uuid"
          AND e2."name" = c."name"
          AND e2."project_id" = c."project_id"
          AND e2."entity_type_id" = c."entity_type_id"
          AND e2."uuid" <> c."uuid"
        LIMIT 1
    ) AS "merged_into_uuid",
    r."new_entity_uuid" AS "new_parent_uuid"
FROM "entity" AS c
JOIN "tmp_episode_entity_remap" AS r ON r."old_entity_uuid" = c."parent_id";

UPDATE "seedance2_ai_generate_entity"
SET "entity_id" = (
    SELECT m."merged_into_uuid"
    FROM "tmp_episode_child_merge" AS m
    WHERE m."child_uuid" = "seedance2_ai_generate_entity"."entity_id"
)
WHERE "entity_id" IN (
    SELECT "child_uuid" FROM "tmp_episode_child_merge" WHERE "merged_into_uuid" IS NOT NULL
);

DELETE FROM "entity"
WHERE "uuid" IN (
    SELECT "child_uuid" FROM "tmp_episode_child_merge" WHERE "merged_into_uuid" IS NOT NULL
);

UPDATE "entity"
SET "parent_id" = (
    SELECT m."new_parent_uuid"
    FROM "tmp_episode_child_merge" AS m
    WHERE m."child_uuid" = "entity"."uuid"
)
WHERE "uuid" IN (
    SELECT "child_uuid" FROM "tmp_episode_child_merge" WHERE "merged_into_uuid" IS NULL
);

DELETE FROM "entity"
WHERE "uuid" IN (SELECT "old_entity_uuid" FROM "tmp_episode_entity_remap");

PRAGMA legacy_alter_table = ON;

DROP TABLE IF EXISTS "seedance2_ai_generate_entity_backup";

CREATE TABLE "seedance2_ai_generate_entity_backup" (
    "id"             INTEGER PRIMARY KEY AUTOINCREMENT,
    "uuid_id"        BLOB    NOT NULL UNIQUE,
    "ai_episode_id"  BLOB,
    "entity_id"      BLOB    NOT NULL,
    "ai_category_id" BLOB,
    "preview_file"   BLOB,
    "generate_count" INTEGER DEFAULT 0,
    "main_task_id"   BLOB,
    CONSTRAINT fk_seedance2_ai_generate_entity_ai_episode_id_to_seedance2_ai_episode_uuid_id
        FOREIGN KEY ("ai_episode_id") REFERENCES "seedance2_ai_episode" ("uuid_id") ON DELETE CASCADE ON UPDATE NO ACTION,
    CONSTRAINT fk_seedance2_ai_generate_entity_entity_id_to_entity_uuid
        FOREIGN KEY ("entity_id") REFERENCES "entity" ("uuid") ON DELETE CASCADE ON UPDATE NO ACTION,
    CONSTRAINT fk_seedance2_ai_generate_entity_ai_category_id_to_seedance2_ai_category_uuid_id
        FOREIGN KEY ("ai_category_id") REFERENCES "seedance2_ai_category" ("uuid_id") ON DELETE SET NULL ON UPDATE NO ACTION,
    CONSTRAINT fk_seedance2_ai_generate_entity_preview_file_to_seedance2_ai_preview_file_uuid_id
        FOREIGN KEY ("preview_file") REFERENCES "seedance2_ai_preview_file" ("uuid_id") ON DELETE SET NULL ON UPDATE NO ACTION,
    CONSTRAINT fk_seedance2_ai_generate_entity_main_task_id_to_seedance2_task_2_uuid_id
        FOREIGN KEY ("main_task_id") REFERENCES "seedance2_task_2" ("uuid_id") ON DELETE SET NULL ON UPDATE NO ACTION
);

INSERT INTO "seedance2_ai_generate_entity_backup" (
    "id",
    "uuid_id",
    "ai_episode_id",
    "entity_id",
    "ai_category_id",
    "preview_file",
    "generate_count",
    "main_task_id"
)
SELECT
    "id",
    "uuid_id",
    "ai_episode_id",
    "entity_id",
    "ai_category_id",
    "preview_file",
    "generate_count",
    "main_task_id"
FROM "seedance2_ai_generate_entity";

DROP TABLE "seedance2_ai_generate_entity";

ALTER TABLE "seedance2_ai_generate_entity_backup" RENAME TO "seedance2_ai_generate_entity";

PRAGMA legacy_alter_table = OFF;

CREATE INDEX IF NOT EXISTS idx_seedance2_ai_generate_entity_ai_episode_id_index
    ON "seedance2_ai_generate_entity" ("ai_episode_id");

CREATE INDEX IF NOT EXISTS idx_seedance2_ai_generate_entity_entity_id_index
    ON "seedance2_ai_generate_entity" ("entity_id");

CREATE INDEX IF NOT EXISTS idx_seedance2_ai_generate_entity_ai_category_id_index
    ON "seedance2_ai_generate_entity" ("ai_category_id");

CREATE INDEX IF NOT EXISTS idx_seedance2_ai_generate_entity_preview_file_index
    ON "seedance2_ai_generate_entity" ("preview_file");

CREATE INDEX IF NOT EXISTS idx_seedance2_ai_generate_entity_main_task_id_index
    ON "seedance2_ai_generate_entity" ("main_task_id");

DROP TABLE "tmp_episode_child_merge";
DROP TABLE "tmp_episode_entity_remap";
