/**
 * @file LiveDoc.cpp
 * @brief Implementation of the shared text on top of the Yrs C interface.
 */

#include "LiveDoc.h"

extern "C" {
#include "libyrs.h"
}

#include <QRandomGenerator>

namespace {

const char kText[] = "text";
const char kLocal[] = "local";
const char kRemote[] = "remote";
const char kObserver[] = "mastertex";

/**
 * @brief Copies a buffer returned by Yrs and frees it.
 *
 * @param data Buffer.
 * @param length Its length.
 */
QByteArray takeBinary(char *data, uint32_t length)
{
    QByteArray out(data, int(length));
    ybinary_destroy(data, length);
    return out;
}

} // namespace

LiveDoc::LiveDoc(quint64 clientId)
{
    // Yrs client ids are 53-bit numbers.
    m_clientId = clientId ? clientId : (QRandomGenerator::global()->generate64() & ((quint64(1) << 53) - 1)) | 1;
    YOptions options = yoptions();
    options.id = m_clientId;
    options.flags = Y_OFFSET_UTF16;
    m_doc = ydoc_new_with_options(options);
    m_text = ytext(m_doc, kText);
    ytext_observe(m_text, uint32_t(sizeof(kObserver) - 1), kObserver, this, &LiveDoc::observe);
    YUndoManagerOptions undoOptions;
    undoOptions.capture_timeout_millis = 600;   // typing within this time is one undo step
    m_undo = yundo_manager(&undoOptions);
    yundo_manager_add_scope(m_undo, m_doc, m_text);
    yundo_manager_add_origin(m_undo, uint32_t(sizeof(kLocal) - 1), kLocal);
}

LiveDoc::~LiveDoc()
{
    yundo_manager_destroy(m_undo);
    yunobserve(m_text, uint32_t(sizeof(kObserver) - 1), kObserver);
    ydoc_destroy(m_doc);
}

QString LiveDoc::text() const
{
    YTransaction *txn = ydoc_read_transaction(m_doc);
    char *s = ytext_string(m_text, txn);
    const QString out = QString::fromUtf8(s);
    ystring_destroy(s);
    ytransaction_commit(txn);
    return out;
}

int LiveDoc::length() const
{
    YTransaction *txn = ydoc_read_transaction(m_doc);
    const int n = int(ytext_len(m_text, txn));
    ytransaction_commit(txn);
    return n;
}

QByteArray LiveDoc::stateVector() const
{
    YTransaction *txn = ydoc_read_transaction(m_doc);
    uint32_t len = 0;
    char *sv = ytransaction_state_vector_v1(txn, &len);
    ytransaction_commit(txn);
    return takeBinary(sv, len);
}

QByteArray LiveDoc::diff(const QByteArray &remoteStateVector) const
{
    YTransaction *txn = ydoc_read_transaction(m_doc);
    uint32_t len = 0;
    char *d = ytransaction_state_diff_v1(txn, remoteStateVector.isEmpty() ? nullptr : remoteStateVector.constData(),
                                         uint32_t(remoteStateVector.size()), &len);
    ytransaction_commit(txn);
    return takeBinary(d, len);
}

QByteArray LiveDoc::changesSince(const QByteArray &stateVectorBefore) const
{
    return diff(stateVectorBefore);
}

QByteArray LiveDoc::replace(int position, int removed, const QString &inserted)
{
    const int len = length();
    position = qBound(0, position, len);
    removed = qBound(0, removed, len - position);
    if (removed == 0 && inserted.isEmpty()) return QByteArray();
    const QByteArray before = stateVector();
    YTransaction *txn = ydoc_write_transaction(m_doc, uint32_t(sizeof(kLocal) - 1), kLocal);
    if (removed > 0) ytext_remove_range(m_text, txn, uint32_t(position), uint32_t(removed));
    if (!inserted.isEmpty()) {
        const QByteArray utf8 = inserted.toUtf8();
        ytext_insert(m_text, txn, uint32_t(position), utf8.constData(), nullptr);
    }
    ytransaction_commit(txn);
    return changesSince(before);
}

QByteArray LiveDoc::setText(const QString &text)
{
    const QString now = this->text();
    if (now == text) return QByteArray();
    int pre = 0;
    const int a = int(now.size()), b = int(text.size());
    while (pre < a && pre < b && now[pre] == text[pre]) ++pre;
    int suf = 0;
    while (suf < a - pre && suf < b - pre && now[a - 1 - suf] == text[b - 1 - suf]) ++suf;
    // Don't split a surrogate pair
    if (pre > 0 && QChar(now[pre - 1]).isHighSurrogate()) --pre;
    if (suf > 0 && QChar(now[a - suf]).isLowSurrogate()) --suf;
    return replace(pre, a - pre - suf, text.mid(pre, b - pre - suf));
}

bool LiveDoc::applyUpdate(const QByteArray &update, QList<Change> *changes)
{
    if (update.isEmpty()) return true;
    QList<Change> collected;
    m_collect = &collected;
    YTransaction *txn = ydoc_write_transaction(m_doc, uint32_t(sizeof(kRemote) - 1), kRemote);
    const uint8_t err = ytransaction_apply(txn, update.constData(), uint32_t(update.size()));
    ytransaction_commit(txn);
    m_collect = nullptr;
    if (changes) *changes = collected;
    return err == 0;
}

bool LiveDoc::undo(QList<Change> *changes, QByteArray *update)
{
    const QByteArray before = stateVector();
    QList<Change> collected;
    m_collect = &collected;
    const bool ok = yundo_manager_undo(m_undo) == Y_TRUE;
    m_collect = nullptr;
    if (changes) *changes = collected;
    if (update) *update = ok ? changesSince(before) : QByteArray();
    return ok;
}

bool LiveDoc::redo(QList<Change> *changes, QByteArray *update)
{
    const QByteArray before = stateVector();
    QList<Change> collected;
    m_collect = &collected;
    const bool ok = yundo_manager_redo(m_undo) == Y_TRUE;
    m_collect = nullptr;
    if (changes) *changes = collected;
    if (update) *update = ok ? changesSince(before) : QByteArray();
    return ok;
}

bool LiveDoc::canUndo() const { return yundo_manager_undo_stack_len(m_undo) > 0; }
bool LiveDoc::canRedo() const { return yundo_manager_redo_stack_len(m_undo) > 0; }
void LiveDoc::endUndoStep() { yundo_manager_stop(m_undo); }

// Text event -> list of changes (retain / delete / insert, in order).
void LiveDoc::observe(void *self, const YTextEvent *event)
{
    auto *doc = static_cast<LiveDoc *>(self);
    if (!doc->m_collect) return;   // our own local edits
    uint32_t n = 0;
    YDeltaOut *delta = ytext_event_delta(event, &n);
    int pos = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const YDeltaOut &d = delta[i];
        if (d.tag == Y_EVENT_CHANGE_RETAIN) {
            pos += int(d.len);
        } else if (d.tag == Y_EVENT_CHANGE_DELETE) {
            doc->m_collect->append({pos, int(d.len), QString()});
        } else if (d.tag == Y_EVENT_CHANGE_ADD && d.insert) {
            QString s;
            if (d.insert->tag == Y_JSON_STR && d.insert->value.str) s = QString::fromUtf8(d.insert->value.str);
            doc->m_collect->append({pos, 0, s});
            pos += int(s.size());
        }
    }
    ytext_delta_destroy(delta, n);
}
