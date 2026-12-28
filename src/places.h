#pragma once

#include <QString>

struct Places {
    QString data;
    QString config;
    QString cache;
    QString secretTool = "secret-tool";

    static Places standard();
    QString instance() const;
    QString library() const { return data + "/library.sqlite"; }
    QString settings() const { return config + "/settings.json"; }
    QString highlighters() const { return config + "/highlight-profile.json"; }
    QString covers() const { return cache + "/covers"; }
    QString proposal(const QString &token) const { return cache + "/proposals/" + token + ".json"; }
};
