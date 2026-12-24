#pragma once
#include "screen.h"

// Reads what is written in a picture, with the text recognition that is part of Windows. It is only loaded while there is something
// to read.
class Reader {
public:
    Reader();
    ~Reader();
    // Whether this Windows can read English.
    bool able();
    std::vector<std::wstring> read(const Grey& picture);
    void rest();

private:
    struct Engine;
    std::unique_ptr<Engine> engine_;
};
