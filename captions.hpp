#pragma once
#include <deque>
#include <sstream>
struct CaptionFlow
{
    struct Row { W text; ULONGLONG born, changed; size_t prior = 0; };
    std::deque<Row> rows;
    std::deque<W> pending;
    int limit = 5, hold = 4000;
    bool down = false, fresh = true;
    ULONGLONG next = 0;
    RECT screen{};
    bool dirty = false;
    void reset()
    {
        rows.clear();
        pending.clear();
        next = 0;
        fresh = true;
        dirty = true;
    }
    void enqueue(const W &text, bool end)
    {
        std::wistringstream input(text);
        W word;
        while (input >> word)
        {
            // Avoid splitting UTF-16 surrogate pairs in scripts without spaces.
            if (word.size() > 2 && word[0] >= 0x3000 && word[0] <= 0x9fff)
            {
                for (size_t i=0; i<word.size();)
                {
                    size_t n = std::min<size_t>(3,word.size()-i);
                    if (IS_HIGH_SURROGATE(word[i+n-1]) && i+n < word.size()) ++n;
                    pending.push_back(word.substr(i,n));
                    i+=n;
                }
            }
            else pending.push_back(word);
        }
        if (end && (pending.empty() || !pending.back().empty())) pending.emplace_back();
    }
    static float ease(ULONGLONG age, int duration)
    {
        float t = std::min(1.f, float(age)/duration);
        return t*t*(3-2*t);
    }
    bool tick(ULONGLONG now, const Style &style, std::vector<VisibleRow> &result)
    {
        constexpr int fade = 520;
        while (!rows.empty() && now >= rows.front().changed+hold+fade)
        {
            rows.pop_front();
            dirty = true;
        }
        while (!pending.empty() && pending.front().empty())
        {
            fresh = true;
            pending.pop_front();
        }
        if (!pending.empty() && now >= next)
        {
            const W &word = pending.front();
            bool join = word[0] >= 0x3000 && word[0] <= 0x9fff;
            W candidate;
            if (!fresh && !rows.empty())
                candidate = rows.back().text + (join ? L"" : L" ") + word;
            bool newline = candidate.empty() || !fitsLine(candidate,style,trackWidth(style,screen));
            int maxRows = std::min(limit,std::max(1,int(screen.bottom-screen.top-8)/lineHeight(style)));
            if (!newline || (int)rows.size() < maxRows)
            {
                if (newline) rows.push_back({word,now,now});
                else { rows.back().prior=rows.back().text.size(); rows.back().text = candidate; rows.back().changed = now; }
                fresh = false;
                pending.pop_front();
                next = now + (pending.size()>12 ? 55 : pending.size()>5 ? 85 : 115);
                dirty = true;
            }
        }
        bool redraw = dirty;
        dirty = false;
        float slot = 0;
        for (auto it=rows.rbegin(); it!=rows.rend(); ++it)
        {
            ULONGLONG age=now-it->born, elapsed=now-it->changed;
            float entry = ease(age,220);
            float opacity = ease(age,125);
            if (elapsed > (ULONGLONG)hold)
                opacity *= 1-ease(elapsed-hold,fade);
            if (age<220 || elapsed<110 || elapsed >= (ULONGLONG)hold) redraw=dirty=true;
            result.push_back({it->text,slot,int(100*opacity+0.5f),it->prior,ease(elapsed,110)});
            slot+=entry;
        }
        return redraw;
    }
};
