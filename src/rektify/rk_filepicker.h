#pragma once

#include <QString>
#include <functional>

// Asks the user where to save a file. The real one goes through
// xdg-desktop-portal; tests hand the backend a fake that answers right away.
class RektifyFilePicker {
public:
    virtual ~RektifyFilePicker() = default;

    // Calls done with the chosen local path, or an empty path and an error
    // (empty too when the user just cancelled).
    virtual void saveFile(const QString &title, const QString &suggestedName,
                          std::function<void(const QString &path, const QString &error)> done) = 0;
};
