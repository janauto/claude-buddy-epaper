#include "data.h"
#include "ble_bridge.h"
#include "stats.h"
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <sys/time.h>
#include <esp_timer.h>
#include <esp_log.h>
#include "cJSON.h"

#define TAG "data"

static int64_t s_lastLiveUs = 0;
static char    s_line[1024];
static size_t  s_len = 0;

static int64_t nowUs() { return esp_timer_get_time(); }

bool dataConnected() {
    return s_lastLiveUs != 0 && (nowUs() - s_lastLiveUs) <= 30000000LL;  // 30s
}

void dataInit() { s_lastLiveUs = 0; s_len = 0; }

static void ack(const char* cmd, bool ok) {
    char buf[64];
    snprintf(buf, sizeof(buf), "{\"ack\":\"%s\",\"ok\":%s,\"n\":0}", cmd, ok ? "true" : "false");
    bleWriteLine(buf);
}

static void sendStatus() {
    char buf[256];
    int up = (int)(nowUs() / 1000000);
    snprintf(buf, sizeof(buf),
        "{\"ack\":\"status\",\"ok\":true,\"data\":{"
        "\"name\":\"Buddy\",\"sec\":true,"
        "\"sys\":{\"up\":%d,\"heap\":0},"
        "\"stats\":{\"appr\":%u,\"deny\":%u,\"lvl\":%u}}}",
        up, statsApprovals(), statsDenials(), statsLevel());
    bleWriteLine(buf);
}

// Parse one complete JSON line into the live state.
static void applyJson(const char* line, TamaState* ts) {
    cJSON* doc = cJSON_Parse(line);
    if (!doc) return;

    // command + ack handling
    cJSON* cmd = cJSON_GetObjectItem(doc, "cmd");
    if (cJSON_IsString(cmd)) {
        const char* c = cmd->valuestring;
        if (!strcmp(c, "status"))      sendStatus();
        else if (!strcmp(c, "owner"))  {
            cJSON* n = cJSON_GetObjectItem(doc, "name");
            if (cJSON_IsString(n)) ownerSet(n->valuestring);
            ack("owner", true);
        }
        else if (!strcmp(c, "name"))   ack("name", true);
        else if (!strcmp(c, "unpair")) { bleClearBonds(); ack("unpair", true); }
        else                           ack(c, false);   // unsupported (e.g. char push)
        s_lastLiveUs = nowUs();
        cJSON_Delete(doc);
        return;
    }

    // time sync: {"time":[epoch_sec, tz_offset_sec]}
    cJSON* t = cJSON_GetObjectItem(doc, "time");
    if (cJSON_IsArray(t) && cJSON_GetArraySize(t) == 2) {
        time_t epoch = (time_t)cJSON_GetArrayItem(t, 0)->valuedouble;
        struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
        settimeofday(&tv, NULL);
        s_lastLiveUs = nowUs();
        cJSON_Delete(doc);
        return;
    }

    // heartbeat snapshot
    cJSON* v;
    if ((v = cJSON_GetObjectItem(doc, "total")))   ts->sessionsTotal   = v->valueint;
    if ((v = cJSON_GetObjectItem(doc, "running"))) ts->sessionsRunning = v->valueint;
    if ((v = cJSON_GetObjectItem(doc, "waiting"))) ts->sessionsWaiting = v->valueint;
    v = cJSON_GetObjectItem(doc, "completed");
    ts->recentlyCompleted = cJSON_IsTrue(v);
    if ((v = cJSON_GetObjectItem(doc, "tokens")) && cJSON_IsNumber(v))
        statsOnBridgeTokens((uint32_t)v->valuedouble);
    if ((v = cJSON_GetObjectItem(doc, "tokens_today")) && cJSON_IsNumber(v))
        ts->tokensToday = (uint32_t)v->valuedouble;
    if ((v = cJSON_GetObjectItem(doc, "msg")) && cJSON_IsString(v)) {
        strncpy(ts->msg, v->valuestring, sizeof(ts->msg) - 1);
        ts->msg[sizeof(ts->msg) - 1] = 0;
    }

    cJSON* entries = cJSON_GetObjectItem(doc, "entries");
    if (cJSON_IsArray(entries)) {
        uint8_t n = 0;
        cJSON* e;
        cJSON_ArrayForEach(e, entries) {
            if (n >= 8) break;
            const char* s = cJSON_IsString(e) ? e->valuestring : "";
            strncpy(ts->lines[n], s, 91); ts->lines[n][91] = 0;
            n++;
        }
        if (n != ts->nLines) ts->lineGen++;
        ts->nLines = n;
    }

    cJSON* pr = cJSON_GetObjectItem(doc, "prompt");
    if (cJSON_IsObject(pr)) {
        cJSON* id = cJSON_GetObjectItem(pr, "id");
        cJSON* tl = cJSON_GetObjectItem(pr, "tool");
        cJSON* hi = cJSON_GetObjectItem(pr, "hint");
        strncpy(ts->promptId,   cJSON_IsString(id) ? id->valuestring : "", sizeof(ts->promptId) - 1);
        strncpy(ts->promptTool, cJSON_IsString(tl) ? tl->valuestring : "", sizeof(ts->promptTool) - 1);
        strncpy(ts->promptHint, cJSON_IsString(hi) ? hi->valuestring : "", sizeof(ts->promptHint) - 1);
        ts->promptId[sizeof(ts->promptId)-1] = 0;
        ts->promptTool[sizeof(ts->promptTool)-1] = 0;
        ts->promptHint[sizeof(ts->promptHint)-1] = 0;
    } else {
        ts->promptId[0] = ts->promptTool[0] = ts->promptHint[0] = 0;
    }

    ts->lastUpdated = (uint32_t)(nowUs() / 1000);
    s_lastLiveUs = nowUs();
    cJSON_Delete(doc);
}

void dataPoll(TamaState* ts) {
    while (bleAvailable()) {
        int c = bleRead();
        if (c < 0) break;
        if (c == '\n' || c == '\r') {
            if (s_len > 0) {
                s_line[s_len] = 0;
                if (s_line[0] == '{') applyJson(s_line, ts);
                s_len = 0;
            }
        } else if (s_len < sizeof(s_line) - 1) {
            s_line[s_len++] = (char)c;
        }
    }

    ts->connected = dataConnected();
    if (!ts->connected) {
        ts->sessionsTotal = ts->sessionsRunning = ts->sessionsWaiting = 0;
        ts->recentlyCompleted = false;
        ts->promptId[0] = 0;
        strncpy(ts->msg, "No Claude connected", sizeof(ts->msg) - 1);
        ts->msg[sizeof(ts->msg) - 1] = 0;
    }
}

void dataSendPermission(const char* id, const char* decision) {
    char buf[128];
    snprintf(buf, sizeof(buf),
        "{\"cmd\":\"permission\",\"id\":\"%s\",\"decision\":\"%s\"}", id, decision);
    bleWriteLine(buf);
}
