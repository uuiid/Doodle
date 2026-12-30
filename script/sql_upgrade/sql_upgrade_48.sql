-- user_version: 49

CREATE TEMP TABLE "tmp_ai_generate_entity_map" (
    "generate_uuid" BLOB NOT NULL PRIMARY KEY,
    "entity_uuid"   BLOB
);

INSERT INTO "tmp_ai_generate_entity_map" ("generate_uuid", "entity_uuid")
SELECT g."uuid_id", g."shot_uuid_id"
FROM "seedance2_ai_generate_entity" AS g
JOIN "entity" AS en ON en."uuid" = g."shot_uuid_id";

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
    (
        SELECT g2."description"
        FROM "seedance2_ai_generate_entity" AS g2
        WHERE g2."ai_category_id" IS NOT NULL
          AND g2."project_uuid_id" = g."project_uuid_id"
          AND g2."name" = g."name"
          AND g2."description" IS NOT NULL
          AND g2."description" <> ''
        ORDER BY g2."id" DESC
        LIMIT 1
    ),
    0,
    0,
    NULL,
    0,
    0,
    0,
    'standby',
    g."project_uuid_id",
    x'6461808E5FC64182B99A44B7855249ED',
    NULL,
    NULL,
    NULL,
    NULL,
    (
        SELECT MIN(sp."created_user_id")
        FROM "seedance2_ai_category" AS d
        JOIN "seedance2_subproject" AS sp ON sp."uuid_id" = d."subproject_id"
        WHERE d."uuid_id" = g."ai_category_id"
    )
FROM "seedance2_ai_generate_entity" AS g
JOIN "seedance2_ai_category" AS d ON d."uuid_id" = g."ai_category_id"
WHERE g."shot_uuid_id" IS NULL
  AND NOT EXISTS (
      SELECT 1
      FROM "entity" AS en
      WHERE en."project_id" = g."project_uuid_id"
        AND en."entity_type_id" = x'6461808E5FC64182B99A44B7855249ED'
        AND en."name" = g."name"
        AND en."parent_id" IS NULL
  )
GROUP BY g."project_uuid_id", g."name";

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
    (
        SELECT g2."description"
        FROM "seedance2_ai_generate_entity" AS g2
        WHERE g2."ai_episode_id" = g."ai_episode_id"
          AND g2."name" = g."name"
          AND g2."shot_uuid_id" IS NULL
          AND g2."ai_category_id" IS NULL
          AND g2."description" IS NOT NULL
          AND g2."description" <> ''
        ORDER BY g2."id" DESC
        LIMIT 1
    ),
    0,
    0,
    NULL,
    0,
    0,
    0,
    'standby',
    ep."project_id",
    x'C8B65AC0E0B74DA5B4D29B466BE0788E',
    ep."uuid",
    NULL,
    NULL,
    NULL,
    ep."created_by"
FROM "seedance2_ai_generate_entity" AS g
JOIN "seedance2_ai_episode" AS e ON e."uuid_id" = g."ai_episode_id"
JOIN "entity" AS ep ON ep."uuid" = e."entity_id"
WHERE g."shot_uuid_id" IS NULL
  AND g."ai_category_id" IS NULL
  AND NOT EXISTS (
      SELECT 1
      FROM "entity" AS en
      WHERE en."project_id" = ep."project_id"
        AND en."entity_type_id" = x'C8B65AC0E0B74DA5B4D29B466BE0788E'
        AND en."name" = g."name"
        AND en."parent_id" = ep."uuid"
  )
GROUP BY ep."project_id", ep."uuid", g."name";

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
    (
        SELECT g2."description"
        FROM "seedance2_ai_generate_entity" AS g2
        WHERE g2."ai_episode_id" IS NULL
          AND g2."shot_uuid_id" IS NULL
          AND g2."ai_category_id" IS NULL
          AND g2."project_uuid_id" = g."project_uuid_id"
          AND g2."name" = g."name"
          AND g2."description" IS NOT NULL
          AND g2."description" <> ''
        ORDER BY g2."id" DESC
        LIMIT 1
    ),
    0,
    0,
    NULL,
    0,
    0,
    0,
    'standby',
    g."project_uuid_id",
    x'C8B65AC0E0B74DA5B4D29B466BE0788E',
    NULL,
    NULL,
    NULL,
    NULL,
    NULL
FROM "seedance2_ai_generate_entity" AS g
WHERE g."shot_uuid_id" IS NULL
  AND g."ai_category_id" IS NULL
  AND g."ai_episode_id" IS NULL
  AND NOT EXISTS (
      SELECT 1
      FROM "entity" AS en
      WHERE en."project_id" = g."project_uuid_id"
        AND en."entity_type_id" = x'C8B65AC0E0B74DA5B4D29B466BE0788E'
        AND en."name" = g."name"
        AND en."parent_id" IS NULL
  )
GROUP BY g."project_uuid_id", g."name";

INSERT INTO "tmp_ai_generate_entity_map" ("generate_uuid", "entity_uuid")
SELECT g."uuid_id", en."uuid"
FROM "seedance2_ai_generate_entity" AS g
JOIN "entity" AS en
    ON en."project_id" = g."project_uuid_id"
   AND en."entity_type_id" = x'6461808E5FC64182B99A44B7855249ED'
   AND en."name" = g."name"
   AND en."parent_id" IS NULL
WHERE g."shot_uuid_id" IS NULL
  AND g."ai_category_id" IS NOT NULL
  AND NOT EXISTS (
      SELECT 1 FROM "tmp_ai_generate_entity_map" AS m WHERE m."generate_uuid" = g."uuid_id"
  );

INSERT INTO "tmp_ai_generate_entity_map" ("generate_uuid", "entity_uuid")
SELECT g."uuid_id", en."uuid"
FROM "seedance2_ai_generate_entity" AS g
JOIN "seedance2_ai_episode" AS e ON e."uuid_id" = g."ai_episode_id"
JOIN "entity" AS ep ON ep."uuid" = e."entity_id"
JOIN "entity" AS en
    ON en."project_id" = ep."project_id"
   AND en."entity_type_id" = x'C8B65AC0E0B74DA5B4D29B466BE0788E'
   AND en."name" = g."name"
   AND en."parent_id" = ep."uuid"
WHERE g."shot_uuid_id" IS NULL
  AND g."ai_category_id" IS NULL
  AND g."ai_episode_id" IS NOT NULL
  AND NOT EXISTS (
      SELECT 1 FROM "tmp_ai_generate_entity_map" AS m WHERE m."generate_uuid" = g."uuid_id"
  );

INSERT INTO "tmp_ai_generate_entity_map" ("generate_uuid", "entity_uuid")
SELECT g."uuid_id", en."uuid"
FROM "seedance2_ai_generate_entity" AS g
JOIN "entity" AS en
    ON en."project_id" = g."project_uuid_id"
   AND en."entity_type_id" = x'C8B65AC0E0B74DA5B4D29B466BE0788E'
   AND en."name" = g."name"
   AND en."parent_id" IS NULL
WHERE g."shot_uuid_id" IS NULL
  AND g."ai_category_id" IS NULL
  AND g."ai_episode_id" IS NULL
  AND NOT EXISTS (
      SELECT 1 FROM "tmp_ai_generate_entity_map" AS m WHERE m."generate_uuid" = g."uuid_id"
  );

UPDATE "entity"
SET "description" = (
    SELECT g."description"
    FROM "seedance2_ai_generate_entity" AS g
    JOIN "tmp_ai_generate_entity_map" AS m ON m."generate_uuid" = g."uuid_id"
    WHERE m."entity_uuid" = "entity"."uuid"
      AND g."description" IS NOT NULL
      AND g."description" <> ''
    ORDER BY g."id" DESC
    LIMIT 1
)
WHERE EXISTS (
    SELECT 1
    FROM "seedance2_ai_generate_entity" AS g
    JOIN "tmp_ai_generate_entity_map" AS m ON m."generate_uuid" = g."uuid_id"
    WHERE m."entity_uuid" = "entity"."uuid"
      AND g."description" IS NOT NULL
      AND g."description" <> ''
);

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
    g."id",
    g."uuid_id",
    g."ai_episode_id",
    m."entity_uuid",
    g."ai_category_id",
    g."preview_file",
    g."generate_count",
    g."main_task_id"
FROM "seedance2_ai_generate_entity" AS g
LEFT JOIN "tmp_ai_generate_entity_map" AS m ON m."generate_uuid" = g."uuid_id";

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

DROP TABLE "tmp_ai_generate_entity_map";
