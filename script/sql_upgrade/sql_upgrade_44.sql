-- user_version: 45

ALTER TABLE "seedance2_task_2" ADD COLUMN "entity_id" TEXT;

CREATE INDEX IF NOT EXISTS idx_seedance2_task_2_project_uuid_id_entity_id_created_at_index
    ON "seedance2_task_2" ("project_uuid_id", "entity_id", "created_at");
