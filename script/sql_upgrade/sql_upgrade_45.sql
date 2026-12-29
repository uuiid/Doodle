-- user_version: 46

UPDATE "server_task_info_tab"
SET "type" = 'unknown',
    "status" = 'canceled',
    "run_computer_id" = NULL,
    "end_time" = COALESCE("end_time", CURRENT_TIMESTAMP)
WHERE "type" = 'ai_light' AND "status" IN ('submitted', 'assigned', 'running');

UPDATE "server_task_info_tab"
SET "type" = 'unknown'
WHERE "type" = 'ai_light';
