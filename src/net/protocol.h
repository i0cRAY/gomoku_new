#pragma once

#include <QByteArray>

#include <optional>

#include "core/messages.h"

// 區網協定（design §4.9）：每則訊息是一行 JSON，以 '\n' 結尾。編解碼都是純函式。
// 訊息型別定義在 core/messages.h

// 回傳一行 JSON（含結尾的 '\n'）
QByteArray encodeMessage(const Message&);
// 壞掉的 JSON、未知的 type、缺欄位或型別不符時回傳 nullopt，不會崩潰。結尾的 '\n' 可有可無
std::optional<Message> decodeMessage(const QByteArray& line);
