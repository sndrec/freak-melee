#include "native_hub_news.h"
#include "native_hub_notice.h"
#include "native_hub_announcements.h"
#include "native_news_text.h"
#include <melee/gm/native_community.h>
#include <melee/gm/native_feedback.h>
#include <melee/gm/native_services.h>
#include <melee/mn/native_menu_scene.h>
extern "C" {
#include <sysdolphin/baselib/controller.h>
}
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_misc.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace {
    NativeCommunityView community;
    bool attempted, started, article_open, loading_page;
    NativeHubPage return_page = NativeHubPage_Workshop;
    char selected_article[37];
    bool awaiting_article;
    char ticker_text[961]; float ticker_offset;
    uint64_t ticker_time;
    unsigned history_offset, article_offset, line_count;
    unsigned scroll_total, scroll_shown;
    bool dragging_scroll;
    uint64_t next_scroll;
    struct Line { unsigned start, length; unsigned char size, indent; };
    Line lines[32001];
    char source_body[128001];
    NativeNewsText article_text;
    constexpr float body_left = 55, body_width = 520, body_top = 176, body_bottom = 383;
    constexpr uint32_t gold = 0xE5C361FF, muted = 0xB9ADBDFF;

    void date(uint64_t stamp, char (&output)[32])
    {
        const time_t seconds = time_t(stamp / 1000);
        tm local{};
        if (!localtime_s(&local, &seconds)) std::strftime(output, sizeof(output), "%b %d, %Y", &local);
        else *output = 0;
    }
    void open_article(const char* key)
    {
        if (std::strcmp(selected_article, key)) article_offset = 0;
        if (key != selected_article) std::snprintf(selected_article, sizeof(selected_article), "%s", key);
        article_open = true;
        awaiting_article = !nativeCommunity_RequestArticle(selected_article);
    }
    bool request_history(const char* before)
    {
        if (!nativeCommunity_RequestPage(before)) return false;
        history_offset = 0; loading_page = true; article_open = false;
        return true;
    }
    unsigned character(const char* text, unsigned i)
    {
        ++i;
        while (text[i] && (static_cast<unsigned char>(text[i]) & 0xC0) == 0x80) ++i;
        return i;
    }
    void layout()
    {
        if (!std::strcmp(community.article.body, source_body)) return;
        std::snprintf(source_body, sizeof(source_body), "%s", community.article.body);
        nativeNewsText_Parse(source_body, article_text);
        const char* body = article_text.body;
        line_count = 0;
        unsigned start = 0;
        while (body[start] && line_count < 32001) {
            unsigned size = 10, indent = 0, prefix = 0;
            while (prefix < 3 && body[start + prefix] == '#') ++prefix;
            if (prefix && body[start + prefix] == ' ') { size = 17 - prefix; start += prefix + 1; }
            else if (body[start] == '-' && body[start + 1] == ' ') indent = 9;
            if (body[start] == '\n') {
                lines[line_count++] = { start, 0, 6, 0 };
                while (body[start] == '\n') ++start;
                continue;
            }
            do {
                unsigned end = start, space = start;
                char sample[512];
                while (body[end] && body[end] != '\n') {
                    const unsigned next = character(body, end), length = next - start;
                    if (length >= sizeof(sample)) break;
                    std::memcpy(sample, body + start, length); sample[length] = 0;
                    if (end > start && nativeMenuFont_Width(NativeMenuFont_Notice, sample, float(size)) > body_width - indent) {
                        if (space > start) end = space;
                        break;
                    }
                    if (body[end] == ' ') space = end;
                    end = next;
                }
                if (end == start) end = character(body, start);
                lines[line_count++] = { start, end - start, static_cast<unsigned char>(size), static_cast<unsigned char>(indent) };
                start = end;
                while (body[start] == ' ') ++start;
            } while (body[start] && body[start] != '\n' && line_count < 32001);
            if (body[start] == '\n') ++start;
        }
    }
    void scrollbar(unsigned count, unsigned shown, unsigned offset)
    {
        scroll_total = count; scroll_shown = shown;
        if (count <= shown) return;
        const float top = body_top, height = body_bottom - body_top;
        nativeMenuPaint_Round(590, top, 5, height, 2, 0x70646D88);
        const float thumb = std::max(10.f, height * shown / count);
        nativeMenuPaint_Round(590, top + (height - thumb) * offset / (count - shown), 5, thumb, 2, gold);
        nativeHub_Region("news-scrollbar", 585, top, 16, height, HubAction::NewsScrollTrack);
    }
    void drag_scroll()
    {
        const float amount = std::clamp((hub.pointer_y - body_top) / (body_bottom - body_top), 0.f, 1.f);
        const unsigned offset = unsigned(std::round(amount * (scroll_total > scroll_shown ? scroll_total - scroll_shown : 0)));
        if (article_open) article_offset = offset;
        else history_offset = offset;
    }
}

void nativeHubNews_Tick()
{
    if (nativeFeedback_IsOpen()) return;
    if (!attempted && hub.initialized) {
        attempted = true;
        char buffer[512]; const char* root = nativeHubCatalog_Root(buffer);
        const char* endpoint = std::getenv("FREAK_MELEE_COMMUNITY_ENDPOINT");
        started = root && nativeCommunity_Start(root, endpoint && *endpoint ? endpoint : NATIVE_COMMUNITY_ENDPOINT);
        nativeHubAnnouncements_Init(root);
    }
    if (!started) return;
    nativeCommunity_Poll(community);
    if (loading_page && !community.busy) loading_page = false;
    if (awaiting_article && !community.busy)
        awaiting_article = !nativeCommunity_RequestArticle(selected_article);
    nativeHubAnnouncements_Tick(community);
}
void nativeHubNews_OpenArticle(const char* id)
{
    if (!id || !*id) return;
    if (hub.page != NativeHubPage_News) return_page = hub.page;
    nativeHub_ChangePage(NativeHubPage_News);
    open_article(id);
}
void nativeHubNews_Input()
{
    if (!hub.visible || hub.page != NativeHubPage_News || nativeMenuScene_Active() || nativeHubNotice_BlocksInput()) {
        dragging_scroll = false; return;
    }
    if (dragging_scroll) {
        if (hub.pressed) drag_scroll();
        else dragging_scroll = false;
    }
    const auto now = SDL_GetTicks();
    for (unsigned port = 0; port < 4; ++port) {
        const auto& pad = HSD_PadCopyStatus[port];
        if (pad.err) continue;
        int direction = (pad.trigger & PAD_BUTTON_DOWN) ? 1 : (pad.trigger & PAD_BUTTON_UP) ? -1 : 0;
        if (!direction && now >= next_scroll) {
            if ((pad.button & PAD_BUTTON_DOWN) || pad.nml_subStickY < -.35f) direction = 1;
            else if ((pad.button & PAD_BUTTON_UP) || pad.nml_subStickY > .35f) direction = -1;
        }
        if (direction) {
            nativeHubNews_Scroll(direction * 3);
            next_scroll = now + 160;
            break;
        }
        break;
    }
}
void nativeHubNews_Ticker()
{
    constexpr float x = 337, y = 57, width = 238, height = 21;
    const auto& headline = community.feed.headline;
    const char* text = *headline.ticker ? headline.ticker : headline.title;
    if (std::strcmp(ticker_text, text)) {
        std::snprintf(ticker_text, sizeof(ticker_text), "%s", text); ticker_offset = 0;
    }
    const uint64_t now = SDL_GetTicks();
    const float text_width = nativeMenuFont_Width(NativeMenuFont_MenuCaption, text, 12);
    const float period = std::max(width, text_width) + 55;
    if (ticker_time)
        ticker_offset = std::fmod(ticker_offset + std::min<uint64_t>(100, now - ticker_time) * .024f, period);
    ticker_time = now;
    nativeMenuFont_Clip(x, x + width, 16);
    nativeMenuPaint_Text(text, x + 16 - ticker_offset, y + 4, text_width + 1, 12, gold, NativeMenuFont_MenuCaption);
    nativeMenuPaint_Text(text, x + 16 + period - ticker_offset, y + 4, text_width + 1, 12, gold, NativeMenuFont_MenuCaption);
    nativeMenuFont_Clip(0, 0, 0);
    nativeHub_Region("news-ticker", x, y, width, height, HubAction::News);
}
void nativeHubNews_Render()
{
    nativeMenuPaint_Text("News", 45, 45, 540, 30, gold, NativeMenuFont_MenuCaption);
    nativeHub_Panel(40, 100, 560, 294);
    nativeHub_Button("news-back", "< Back", 40, 407, 110, 28, HubAction::Back);
    if (article_open) {
        const bool valid = community.article.available && !std::strcmp(selected_article, community.article.headline.id);
        nativeHub_Button("news-history", "News history", 55, 110, 130, 28, HubAction::NewsHistory);
        nativeHub_Button("news-refresh", "Refresh", 490, 110, 95, 28, HubAction::NewsRefresh, 0, false, !community.busy);
        if (!valid) {
            nativeMenuPaint_Text((community.busy || awaiting_article) ? "Loading article..." : *community.article.error ? community.article.error : "Choose an article.",
                55, 180, 520, 12, muted);
            return;
        }
        nativeMenuPaint_Text(community.article.headline.title, 55, 144, 520, 17, gold, NativeMenuFont_MenuOption);
        char published[32]{}; date(community.article.headline.published_at, published);
        nativeMenuPaint_Text(published, 55, 164, 520, 8, muted);
        layout();
        article_offset = std::min(article_offset, line_count ? line_count - 1 : 0);
        float y = body_top; unsigned shown = 0, link_index = 0;
        for (unsigned i = article_offset; i < line_count; ++i) {
            const auto& row = lines[i];
            if (y + row.size > body_bottom) break;
            char text[512]; std::memcpy(text, article_text.body + row.start, row.length); text[row.length] = 0;
            nativeMenuPaint_Text(text, body_left + row.indent, y, body_width - row.indent, row.size,
                row.size > 10 ? gold : 0xF2ECEDFF);
            while (link_index < article_text.link_count &&
                article_text.links[link_index].start + article_text.links[link_index].length <= row.start) ++link_index;
            for (unsigned link = link_index; link < article_text.link_count; ++link) {
                const auto& item = article_text.links[link];
                if (item.start >= row.start + row.length) break;
                const unsigned start = std::max(row.start, item.start), end = std::min(row.start + row.length, item.start + item.length);
                if (end <= start) continue;
                char prefix[512]; std::memcpy(prefix, text, start-row.start); prefix[start-row.start] = 0;
                char label[512]; std::memcpy(label, article_text.body + start, end-start); label[end-start] = 0;
                const float x = body_left + row.indent + nativeMenuFont_Width(NativeMenuFont_Notice, prefix, row.size);
                const float width = nativeMenuFont_Width(NativeMenuFont_Notice, label, row.size);
                const bool hover = nativeHub_Hover(x, y-2, width, row.size+5);
                nativeMenuPaint_Text(label, x, y, width+1, row.size, hover ? gold : 0xA6DCEAFF);
                nativeMenuPaint_Rect(x, y+row.size+1, width, 0.6f, hover ? gold : 0xA6DCEAAA);
                char id[40]; std::snprintf(id, sizeof(id), "news-link-%u-%u", link, i);
                nativeHub_Region(id, x, y-2, width, row.size+5, HubAction::NewsLink, int(link));
            }
            y += row.size + 5; ++shown;
        }
        scrollbar(line_count, shown, article_offset);
        nativeHub_Button("news-up", "Up", 456, 407, 60, 28, HubAction::NewsScroll, -5, false, article_offset != 0);
        nativeHub_Button("news-down", "Down", 525, 407, 75, 28, HubAction::NewsScroll, 5, false, article_offset + shown < line_count);
        if (*community.article.error) nativeMenuPaint_Text("Offline copy", 170, 418, 270, 9, muted);
        return;
    }
    nativeMenuPaint_Text("News history", 55, 116, 390, 18, gold, NativeMenuFont_MenuOption);
    nativeHub_Button("news-latest", "Latest", 490, 110, 95, 28, HubAction::NewsLatest, 0, false, !community.busy);
    if (loading_page || !community.page.available) {
        nativeMenuPaint_Text(community.busy ? "Loading news..." : *community.page.error ? community.page.error : "News is unavailable.", 55, 180, 520, 12, muted);
        return;
    }
    const unsigned end = std::min(community.page.count, history_offset + 8);
    for (unsigned i = history_offset; i < end; ++i) {
        const auto& row = community.page.entries[i];
        const float y = 150 + (i - history_offset) * 29;
        char published[32]{}; date(row.published_at, published);
        nativeHub_Button("news-article", row.title, 55, y, 423, 26, HubAction::NewsArticle, int(i));
        nativeMenuPaint_Text(published, 489, y + 9, 94, 8, muted);
    }
    if (!community.page.count) nativeMenuPaint_Text("No news yet.", 55, 180, 520, 13, muted);
    if (*community.page.error) nativeMenuPaint_Text("Offline copy", 170, 418, 140, 9, muted);
    scrollbar(community.page.count, 8, history_offset);
    nativeHub_Button("news-up", "Up", 331, 407, 60, 28, HubAction::NewsScroll, -5, false, history_offset != 0);
    nativeHub_Button("news-down", "Down", 400, 407, 69, 28, HubAction::NewsScroll, 5, false, end < community.page.count);
    nativeHub_Button("news-older", "Older news", 478, 407, 122, 28, HubAction::NewsOlder, 0, false, !community.busy && *community.page.next);
}
bool nativeHubNews_Activate(HubAction action, int value)
{
    if (action == HubAction::Back && hub.page == NativeHubPage_News) {
        if (article_open) {
            article_open = false;
            if (!community.page.available) request_history(nullptr);
        } else nativeHub_ChangePage(return_page, true);
        return true;
    }
    switch (action) {
    case HubAction::News:
        if (hub.page != NativeHubPage_News) return_page = hub.page;
        nativeHub_ChangePage(NativeHubPage_News);
        if (*community.feed.headline.id) open_article(community.feed.headline.id);
        else request_history(nullptr);
        return true;
    case HubAction::NewsHistory:
        article_open = false;
        if (!community.page.available) request_history(nullptr);
        return true;
    case HubAction::NewsLatest: request_history(nullptr); return true;
    case HubAction::NewsOlder: request_history(community.page.next); return true;
    case HubAction::NewsArticle:
        if (unsigned(value) < community.page.count) open_article(community.page.entries[value].id);
        return true;
    case HubAction::NewsScroll: nativeHubNews_Scroll(value); return true;
    case HubAction::NewsScrollTrack: drag_scroll(); dragging_scroll = true; return true;
    case HubAction::NewsRefresh:
        if (article_open) open_article(selected_article);
        else request_history(nullptr);
        return true;
    case HubAction::NewsLink:
        if (article_open && unsigned(value) < article_text.link_count) {
            const auto& link = article_text.links[value]; char url[2049];
            if (nativeNewsText_ValidUrl(source_body + link.url_start, link.url_length)) {
                std::memcpy(url, source_body + link.url_start, link.url_length); url[link.url_length] = 0;
                if (!SDL_OpenURL(url)) nativeHub_Notice("Could not open this link in your browser.");
            }
        }
        return true;
    default: return false;
    }
}
void nativeHubNews_Scroll(int rows)
{
    if (article_open) article_offset = unsigned(std::clamp(int(article_offset) + rows, 0, std::max(0, int(line_count) - 1)));
    else history_offset = unsigned(std::clamp(int(history_offset) + rows, 0, std::max(0, int(community.page.count) - 8)));
}
void nativeHubNews_Inspect()
{
    std::fprintf(stderr, "[hub-inspect] hub-news started=%d busy=%d feed=%u available=%d offline=%d headline=%s notices=%u page-count=%u article=%s lines=%u scroll=%u error=%s\n",
        started, community.busy, community.feed_revision, community.feed.available, community.feed.offline,
        community.feed.headline.title, community.feed.count, community.page.count,
        article_open ? selected_article : "", line_count, article_open ? article_offset : history_offset,
        article_open ? community.article.error : community.page.error);
    nativeHubAnnouncements_Inspect();
}
void nativeHubNews_Shutdown()
{
    nativeHubAnnouncements_Shutdown();
    nativeCommunity_Shutdown();
    community = {}; attempted = started = article_open = loading_page = false;
    *selected_article = *ticker_text = *source_body = 0; article_text = {};
    ticker_offset = 0; ticker_time = 0;
    history_offset = article_offset = line_count = 0;
    awaiting_article = false;
    dragging_scroll = false; next_scroll = 0;
}
