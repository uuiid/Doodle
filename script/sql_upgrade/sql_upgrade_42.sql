-- user_version: 43

CREATE INDEX IF NOT EXISTS idx_seedance2_task_2_status_created_at_index
    ON "seedance2_task_2" ("status", "created_at");

CREATE INDEX IF NOT EXISTS idx_seedance2_task_2_status_model_name_backend_completion_tokens_subproject_id_ai_generate_entity_id_uuid_id_index
    ON "seedance2_task_2" (
        "status",
        "model_name",
        "backend",
        "completion_tokens",
        "subproject_id",
        "ai_generate_entity_id",
        "uuid_id"
    );
