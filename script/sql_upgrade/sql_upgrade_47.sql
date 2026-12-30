-- user_version: 48

UPDATE "seedance2_ai_episode"
SET "entity_id" = (
    SELECT en."uuid"
    FROM "entity" AS en
    JOIN "seedance2_subproject" AS sp ON sp."uuid_id" = "seedance2_ai_episode"."subproject_id"
    WHERE en."project_id" = sp."project_id"
      AND en."entity_type_id" = x'E00F829381D84F048309A6C2E0F652EC'
      AND en."name" = "seedance2_ai_episode"."name"
      AND en."parent_id" IS NULL
    ORDER BY en."id"
    LIMIT 1
)
WHERE NOT EXISTS (
    SELECT 1
    FROM "entity" AS en
    JOIN "seedance2_subproject" AS sp ON sp."uuid_id" = "seedance2_ai_episode"."subproject_id"
    WHERE en."uuid" = "seedance2_ai_episode"."entity_id"
      AND en."project_id" = sp."project_id"
      AND en."entity_type_id" = x'E00F829381D84F048309A6C2E0F652EC'
);

INSERT INTO "entity" (
    "uuid",
    "name",
    "code",
    "description",
    "shotgun_id",
    "canceled",
    "nb_frames",
    "nb_entities_out",
    "is_casting_standby",
    "is_shared",
    "status",
    "project_id",
    "entity_type_id",
    "parent_id",
    "source_id",
    "preview_file_id",
    "ready_for",
    "created_by"
)
SELECT
    randomblob(16),
    g."name",
    NULL,
    g."description",
    0,
    0,
    NULL,
    0,
    0,
    0,
    'standby',
    g."project_id",
    x'E00F829381D84F048309A6C2E0F652EC',
    NULL,
    NULL,
    NULL,
    NULL,
    g."created_user_id"
FROM (
    SELECT
        sp."project_id" AS "project_id",
        e."name" AS "name",
        MAX(e."description") AS "description",
        MIN(sp."created_user_id") AS "created_user_id"
    FROM "seedance2_ai_episode" AS e
    JOIN "seedance2_subproject" AS sp ON sp."uuid_id" = e."subproject_id"
    WHERE e."entity_id" IS NULL
       OR NOT EXISTS (
           SELECT 1 FROM "entity" AS en
           WHERE en."uuid" = e."entity_id"
             AND en."entity_type_id" = x'E00F829381D84F048309A6C2E0F652EC'
       )
    GROUP BY sp."project_id", e."name"
) AS g;

UPDATE "seedance2_ai_episode"
SET "entity_id" = (
    SELECT en."uuid"
    FROM "entity" AS en
    JOIN "seedance2_subproject" AS sp ON sp."uuid_id" = "seedance2_ai_episode"."subproject_id"
    WHERE en."project_id" = sp."project_id"
      AND en."entity_type_id" = x'E00F829381D84F048309A6C2E0F652EC'
      AND en."name" = "seedance2_ai_episode"."name"
      AND en."parent_id" IS NULL
    ORDER BY en."id"
    LIMIT 1
)
WHERE NOT EXISTS (
    SELECT 1 FROM "entity" AS en
    WHERE en."uuid" = "seedance2_ai_episode"."entity_id"
      AND en."entity_type_id" = x'E00F829381D84F048309A6C2E0F652EC'
);

PRAGMA legacy_alter_table = ON;

DROP TABLE IF EXISTS "seedance2_ai_episode_backup";

CREATE TABLE "seedance2_ai_episode_backup" (
    "id"            INTEGER PRIMARY KEY AUTOINCREMENT,
    "uuid_id"       BLOB    NOT NULL UNIQUE,
    "subproject_id" BLOB    NOT NULL,
    "entity_id"     BLOB    NOT NULL,
    "limit_count"   INTEGER DEFAULT 0,
    "created_at"    TEXT,
    CONSTRAINT fk_seedance2_ai_episode_entity_id_to_entity_uuid
        FOREIGN KEY ("entity_id") REFERENCES "entity" ("uuid") ON DELETE CASCADE ON UPDATE NO ACTION,
    CONSTRAINT fk_seedance2_ai_episode_subproject_id_to_seedance2_subproject_uuid_id
        FOREIGN KEY ("subproject_id") REFERENCES "seedance2_subproject" ("uuid_id") ON DELETE CASCADE ON UPDATE NO ACTION
);

INSERT INTO "seedance2_ai_episode_backup" ("id", "uuid_id", "subproject_id", "entity_id", "limit_count", "created_at")
SELECT "id", "uuid_id", "subproject_id", "entity_id", "limit_count", "created_at"
FROM "seedance2_ai_episode";

DROP TABLE "seedance2_ai_episode";

ALTER TABLE "seedance2_ai_episode_backup" RENAME TO "seedance2_ai_episode";

PRAGMA legacy_alter_table = OFF;

CREATE INDEX IF NOT EXISTS idx_seedance2_ai_episode_entity_id_index
    ON "seedance2_ai_episode" ("entity_id");

CREATE INDEX IF NOT EXISTS idx_seedance2_ai_episode_subproject_id_index
    ON "seedance2_ai_episode" ("subproject_id");
