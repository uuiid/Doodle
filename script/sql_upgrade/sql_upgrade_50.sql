-- user_version: 51

ALTER TABLE "asset_type" ADD COLUMN "entity_category" TEXT NOT NULL DEFAULT 'asset';

UPDATE "asset_type"
SET "entity_category" = 'shot'
WHERE "uuid" IN (
    x'C8B65AC0E0B74DA5B4D29B466BE0788E',
    x'6461808E5FC64182B99A44B7855249ED',
    x'9C966068CDE6433E9A2CB7235739716B'
);

UPDATE "asset_type"
SET "entity_category" = 'episode'
WHERE "uuid" = x'E00F829381D84F048309A6C2E0F652EC';

ALTER TABLE "entity" ADD COLUMN "production_mode" TEXT NOT NULL DEFAULT 'manual';

UPDATE "entity"
SET "production_mode" = 'ai'
WHERE "entity_type_id" = x'6461808E5FC64182B99A44B7855249ED';

UPDATE "entity"
SET "production_mode" = 'half_ai'
WHERE "entity_type_id" = x'9C966068CDE6433E9A2CB7235739716B';

DROP INDEX IF EXISTS "idx_entity_name_project_id_entity_type_id_parent_id_unique";
DROP INDEX IF EXISTS "idx_entity_name_project_id_entity_type_id_unique";

UPDATE "entity"
SET "entity_type_id" = x'C8B65AC0E0B74DA5B4D29B466BE0788E'
WHERE "entity_type_id" = x'6461808E5FC64182B99A44B7855249ED'
  AND (
      EXISTS (
          SELECT 1
          FROM "entity" AS "p"
          WHERE "p"."uuid" = "entity"."parent_id"
            AND "p"."entity_type_id" = x'E00F829381D84F048309A6C2E0F652EC'
      )
      OR EXISTS (
          SELECT 1
          FROM "entity_shot_extend" AS "s"
          WHERE "s"."entity_id" = "entity"."uuid"
      )
  );

UPDATE "entity"
SET "entity_type_id" = x'C8B65AC0E0B74DA5B4D29B466BE0788E'
WHERE "entity_type_id" = x'9C966068CDE6433E9A2CB7235739716B';

INSERT OR IGNORE INTO "task_type_asset_type_link" ("asset_type_id", "task_type_id")
SELECT x'C8B65AC0E0B74DA5B4D29B466BE0788E', "task_type_id"
FROM "task_type_asset_type_link"
WHERE "asset_type_id" IN (
    x'6461808E5FC64182B99A44B7855249ED',
    x'9C966068CDE6433E9A2CB7235739716B'
);

DELETE FROM "task_type_asset_type_link"
WHERE "asset_type_id" = x'9C966068CDE6433E9A2CB7235739716B';

DELETE FROM "project_asset_type_link"
WHERE "asset_type_id" = x'9C966068CDE6433E9A2CB7235739716B';

UPDATE "asset_type"
SET "name" = 'AI资产',
    "short_name" = 'AI资产',
    "entity_category" = 'asset'
WHERE "uuid" = x'6461808E5FC64182B99A44B7855249ED';

DELETE FROM "entity"
WHERE "entity_type_id" = x'8A5067A7F1D849549A1EAC70738FA00D';

DELETE FROM "asset_type"
WHERE "uuid" IN (
    x'9C966068CDE6433E9A2CB7235739716B',
    x'8A5067A7F1D849549A1EAC70738FA00D'
);

CREATE UNIQUE INDEX IF NOT EXISTS "idx_entity_name_project_id_entity_type_id_parent_id_production_mode_unique"
ON "entity" ("name", "project_id", "entity_type_id", "parent_id", "production_mode");

CREATE UNIQUE INDEX IF NOT EXISTS "idx_entity_name_project_id_entity_type_id_production_mode_unique"
ON "entity" ("name", "project_id", "entity_type_id", "production_mode")
WHERE "parent_id" IS NULL;
