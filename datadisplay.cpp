/*
 * Copyright (C) 2004-2009 Alexander Neundorf <neundorf@kde.org> (code used from original CuteCom)
 * Copyright (c) 2015-2016 Meinhard Ritscher <cyc1ingsir@gmail.com>
 * Copyright (c) 2015 Antoine Calando <acalando@free.fr> (displaying Ctrl-characters and ascii for hex)
 * Copyright (c) 2016 Pauli Sundberg <https://github.com/susundberg> (Make several non-printable characters to be
 *grouped)
 * Copyright (c) 2026 riceplus <https://github.com/riceplus> (UTF-8 Chinese support & i18n)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 *
 * For more information on the GPL, please go to:
 * http://www.gnu.org/copyleft/gpl.html
 */

#include "datadisplay.h"
#include "datahighlighter.h"
#include "searchpanel.h"
#include "timeview.h"

#include <QDebug>
#include <QPainter>
#include <QScrollBar>
#include <QTextBlock>

DataDisplay::DataDisplay(QWidget *parent)
    : QWidget(parent)
    , m_dataDisplay(new DataDisplayPrivate(this))
    , m_searchPanel(new SearchPanel(this))
    , m_hexBytes(0)
    , m_hexLeftOver(0)
    , m_displayHex(false)
    , m_displayCtrlCharacters(false)
    , m_linebreakChar('\n')
    , m_previous_ended_with_nl(true)
    , m_redisplay(false)
{
    setupTextFormats();
    m_timestamps = m_dataDisplay->timestamps();
    m_highlighter = new DataHighlighter(m_dataDisplay->document());

    QVBoxLayout *layout = new QVBoxLayout(this);
    // to remove any margin around the layout
    layout->setContentsMargins(QMargins());
    layout->setSpacing(0);

    layout->addWidget(m_dataDisplay);
    layout->addWidget(m_searchPanel);
    m_searchPanel->hide();

    connect(m_searchPanel, &SearchPanel::findNext, this, &DataDisplay::find);
    connect(m_searchPanel, &SearchPanel::textEntered, m_highlighter, &DataHighlighter::setSearchString);
    connect(&m_bufferingIncomingDataTimer, &QTimer::timeout, this, &DataDisplay::displayDataFromBuffer);

    m_bufferingIncomingDataTimer.setSingleShot(true);
}

void DataDisplay::clear()
{
    m_hexBytes = 0;
    m_timestamps->clear();
    m_dataDisplay->clear();
}

void DataDisplay::setReadOnly(bool readonly) { m_dataDisplay->setReadOnly(readonly); }

void DataDisplay::setUndoRedoEnabled(bool enable) { m_dataDisplay->setUndoRedoEnabled(enable); }

/*!
 * Append the data, buffered in m_data to end
 * of the parent's TextEdit view port.
 * Keep selection and scroll position.
 * Called on timer's shot
 *
 * \brief DataDisplay::displayDataFromBuffer
 */
void DataDisplay::displayDataFromBuffer(void)
{
    if (m_data.isEmpty())
        return;

    // Store selection position before appending new data
    QTextCursor cursor = m_dataDisplay->textCursor();
    const int selStart = cursor.selectionStart();
    const int selLength = cursor.selectionEnd() - selStart;

    // stop auto scrolling if the user scrolled to
    // to older data
    QScrollBar *sb = m_dataDisplay->verticalScrollBar();
    int save_scroll = sb->value();
    bool save_max = (save_scroll == sb->maximum());

    m_dataDisplay->moveCursor(QTextCursor::End);
    if (!m_displayHex) {
        m_dataDisplay->textCursor().beginEditBlock();
        foreach (DisplayLine line, m_data) {
            if (!line.segments.isEmpty()) {
                for (const auto &seg : line.segments) {
                    m_dataDisplay->textCursor().insertText(seg.text, seg.format);
                }
            } else if (!line.data.isEmpty()) {
                m_dataDisplay->textCursor().insertText(line.data, *m_format_data);
            }
        }
        m_dataDisplay->textCursor().endEditBlock();
    } else {
        // the last line was incomplete
        // we remove it from the display before redrawing it
        // with the current data added
        if (m_redisplay) {
            m_dataDisplay->moveCursor(QTextCursor::End, QTextCursor::MoveAnchor);
            m_dataDisplay->moveCursor(QTextCursor::StartOfLine, QTextCursor::MoveAnchor);
            m_dataDisplay->moveCursor(QTextCursor::End, QTextCursor::KeepAnchor);
            m_dataDisplay->textCursor().removeSelectedText();
            // textCursor().deletePreviousChar();
        }

        m_dataDisplay->textCursor().beginEditBlock();
        foreach (DisplayLine line, m_data) {
            m_dataDisplay->textCursor().insertText(line.data, *m_format_hex);
            m_dataDisplay->textCursor().insertText(line.trailer, *m_format_ascii);
        }
        m_dataDisplay->textCursor().endEditBlock();
    }
    //        qDebug() << "last TextBlock # " << blockCount() << " length: " << m_timestamps.length();
    //        Q_ASSERT(blockCount() == m_timestamps.length());
    m_data.clear();

    // if any text was selected before appending new data then restore that selection
    if (selLength > 0) {
        // set the anchor - start of the selection
        cursor.setPosition(selStart, QTextCursor::MoveMode::MoveAnchor);
        // set the position - this just selects the text
        cursor.movePosition(QTextCursor::MoveOperation::NextCharacter, QTextCursor::MoveMode::KeepAnchor, selLength);
        m_dataDisplay->setTextCursor(cursor);
    }

    if (save_max)
        sb->setValue(sb->maximum());
    else
        sb->setValue(save_scroll);
}
/*!
 * Prepare data and buffer them in m_data.
 * \brief DataDisplay::displayData
 * \param data
 */
void DataDisplay::displayData(const QByteArray &data)
{
    m_timestamp = QTime::currentTime();

    QByteArray fullInput = m_ansiLeftOver + m_utf8LeftOver + data;
    m_ansiLeftOver.clear();
    m_utf8LeftOver.clear();

    int len = fullInput.size();
    int completeEnd = len;
    if (len > 0) {
        unsigned char last = (unsigned char)fullInput.at(len - 1);
        if (last >= 0x80) {
            int i = len - 1;
            while (i >= 0 && i > len - 4) {
                unsigned char b = (unsigned char)fullInput.at(i);
                if ((b & 0xC0) == 0x80)
                    --i;
                else
                    break;
            }
            if (i >= 0) {
                unsigned char lead = (unsigned char)fullInput.at(i);
                int expected = 0;
                if ((lead & 0xE0) == 0xC0) expected = 2;
                else if ((lead & 0xF0) == 0xE0) expected = 3;
                else if ((lead & 0xF8) == 0xF0) expected = 4;

                if (expected > 0 && (len - i) < expected) {
                    m_utf8LeftOver = fullInput.mid(i);
                    completeEnd = i;
                }
            }
        }
    }

    QByteArray input = fullInput.left(completeEnd);

    // Detect and save incomplete ANSI escape sequences at the end of input
    {
        int ansiStart = -1;
        for (int i = input.size() - 1; i >= 0; --i) {
            unsigned char b = (unsigned char)input.at(i);
            if (b == 0x1B) {
                ansiStart = i;
                break;
            }
            if (b == '[' || b == ';' || (b >= '0' && b <= '9'))
                continue;
            break;
        }
        if (ansiStart >= 0) {
            bool complete = false;
            for (int j = ansiStart + 2; j < input.size(); ++j) {
                unsigned char c = (unsigned char)input.at(j);
                if (c >= 0x40 && c <= 0x7E) {
                    complete = true;
                    break;
                }
            }
            if (!complete) {
                m_ansiLeftOver = input.mid(ansiStart);
                input = input.left(ansiStart);
            }
        }
    }

    if (m_displayHex) {
        bool isFirst = m_data.isEmpty();
        bool redisplay = formatHexData(input);
        if (isFirst)
            m_redisplay = redisplay;
    } else if (!input.contains(m_linebreakChar)) {
        constructDisplayLine(input);
    } else {
        QList<QByteArray> lines;
        int pos = 0;
        int end;
        while ((end = input.indexOf(m_linebreakChar, pos)) != -1) {
            end++;
            lines.append(input.mid(pos, end - pos));
            pos = end;
        }
        if (pos < input.size()) {
            lines.append(input.mid(pos));
        }

        foreach (QByteArray line, lines) {
            constructDisplayLine(line);
        }
    }

    if (!m_bufferingIncomingDataTimer.isActive())
        m_bufferingIncomingDataTimer.start(70);
}

static void applySgr(const QString &paramStr, QTextCharFormat &fmt)
{
    if (paramStr.isEmpty()) {
        fmt = QTextCharFormat();
        return;
    }
    QStringList parts = paramStr.split(';');
    for (const QString &p : parts) {
        bool ok;
        int val = p.toInt(&ok);
        if (!ok) continue;

        switch (val) {
        case 0:  fmt = QTextCharFormat(); break;
        case 1:  fmt.setFontWeight(QFont::Bold); break;
        case 22: fmt.setFontWeight(QFont::Normal); break;
        case 30: fmt.setForeground(QColor(Qt::black)); break;
        case 31: fmt.setForeground(QColor(Qt::red)); break;
        case 32: fmt.setForeground(QColor(Qt::green)); break;
        case 33: fmt.setForeground(QColor(Qt::darkYellow)); break;
        case 34: fmt.setForeground(QColor(Qt::blue)); break;
        case 35: fmt.setForeground(QColor(Qt::magenta)); break;
        case 36: fmt.setForeground(QColor(Qt::cyan)); break;
        case 37: fmt.setForeground(QColor(Qt::white)); break;
        case 39: fmt.setForeground(QBrush()); break;
        case 90: fmt.setForeground(QColor(Qt::darkGray)); break;
        case 91: fmt.setForeground(QColor(255, 85, 85)); break;
        case 92: fmt.setForeground(QColor(85, 255, 85)); break;
        case 93: fmt.setForeground(QColor(255, 255, 85)); break;
        case 94: fmt.setForeground(QColor(85, 85, 255)); break;
        case 95: fmt.setForeground(QColor(255, 85, 255)); break;
        case 96: fmt.setForeground(QColor(85, 255, 255)); break;
        case 97: fmt.setForeground(QColor(Qt::white)); break;
        case 40: fmt.setBackground(QColor(Qt::black)); break;
        case 41: fmt.setBackground(QColor(Qt::red)); break;
        case 42: fmt.setBackground(QColor(Qt::green)); break;
        case 43: fmt.setBackground(QColor(Qt::darkYellow)); break;
        case 44: fmt.setBackground(QColor(Qt::blue)); break;
        case 45: fmt.setBackground(QColor(Qt::magenta)); break;
        case 46: fmt.setBackground(QColor(Qt::cyan)); break;
        case 47: fmt.setBackground(QColor(Qt::white)); break;
        case 49: fmt.setBackground(QBrush()); break;
        }
    }
}

/*!
 * \brief OutputTerminal::constructDisplayLine
 * \param inData
 */
void DataDisplay::constructDisplayLine(const QByteArray &inData)
{
    DisplayLine line;
    QTextCharFormat currentFmt = m_ansiFormatState;

    if (m_previous_ended_with_nl) {
        m_timestamps->append(m_timestamp);
    }

    int start = 0;
    for (int i = 0; i <= inData.size(); i++) {
        bool isNull = (i < inData.size() && (unsigned char)inData.at(i) == 0);
        bool isEnd = (i == inData.size());

        if (isNull || isEnd) {
            if (i > start) {
                QByteArray seg = inData.mid(start, i - start);
                QString decoded = QString::fromUtf8(seg);
                QString plainBuf;
                int segStart = 0;
                for (int k = 0; k < decoded.size(); ++k) {
                    QChar c = decoded.at(k);
                    ushort code = c.unicode();

                    if (code == 0x001B) {
                        if (plainBuf.size() > segStart) {
                            TextSegment ts;
                            ts.text = plainBuf.mid(segStart);
                            ts.format = currentFmt;
                            line.segments.append(ts);
                        }
                        int pos = k + 1;
                        if (pos < decoded.size() && decoded.at(pos) == '[') {
                            pos++;
                            int ps = pos;
                            while (pos < decoded.size()) {
                                QChar tc = decoded.at(pos);
                                if (tc == 'm') {
                                    QString params = decoded.mid(ps, pos - ps);
                                    applySgr(params, currentFmt);
                                    break;
                                }
                                if (tc.isLetter() || tc == '~' || tc == '"')
                                    break;
                                pos++;
                            }
                        }
                        k = pos;
                        segStart = plainBuf.size();
                        continue;
                    }

                    if (code == '\r') {
                        if (m_displayCtrlCharacters)
                            plainBuf += QChar(0x240D);
                        if (m_linebreakChar == '\r')
                            plainBuf += '\n';
                    } else if (code == '\n') {
                        if (m_displayCtrlCharacters)
                            plainBuf += QChar(0x240A);
                        if (m_linebreakChar == '\n')
                            plainBuf += '\n';
                    } else if (code == '\t') {
                        if (m_displayCtrlCharacters)
                            plainBuf += QChar(0x21E5);
                        plainBuf += '\t';
                    } else if (c.isPrint()) {
                        plainBuf += c;
                    } else {
                        plainBuf += QStringLiteral("<0x%1>").arg(code, 4, 16, QChar('0'));
                    }
                }
                if (plainBuf.size() > segStart) {
                    TextSegment ts;
                    ts.text = plainBuf.mid(segStart);
                    ts.format = currentFmt;
                    line.segments.append(ts);
                }
                line.data += plainBuf;
            }

            if (isNull) {
                int cnt = 0;
                while (i < inData.size() && (unsigned char)inData.at(i) == 0) {
                    cnt++;
                    i++;
                }
                i--;
                if (cnt <= 999) {
                    QString bt = (cnt == 1) ? QStringLiteral("<break>\n")
                                            : QStringLiteral("<break x %1>\n").arg(cnt, 3, 10, QChar('0'));
                    line.data += bt;
                    line.segments.append({bt, QTextCharFormat()});
                } else {
                    line.data += QStringLiteral("<break x 999>\n");
                    line.segments.append({QStringLiteral("<break x 999>\n"), QTextCharFormat()});
                    int remaining = cnt - 999;
                    m_data.append(line);
                    line = DisplayLine();
                    m_timestamps->append(m_timestamp);
                    if (remaining > 0) {
                        QString bt = QStringLiteral("<break x %1>\n").arg(remaining, 3, 10, QChar('0'));
                        line.data += bt;
                        line.segments.append({bt, QTextCharFormat()});
                    }
                }
                if (i < inData.size() - 1) {
                    m_data.append(line);
                    line = DisplayLine();
                    m_timestamps->append(m_timestamp);
                }
            }
            start = i + 1;
        }
    }

    if (!line.data.isEmpty()) {
        m_data.append(line);
        m_previous_ended_with_nl = line.data.endsWith('\n');
    }
    m_ansiFormatState = currentFmt;
}

void DataDisplay::setDisplayTime(bool displayTime) { m_dataDisplay->setDisplayTime(displayTime); }

/*!
 * \brief OutputTerminal::setDisplayHex
 * \param displayHex
 */
void DataDisplay::setDisplayHex(bool displayHex)
{
    if (displayHex) {
        if (!m_previous_ended_with_nl) {
            displayData(QByteArray(1, '\n'));
        }
        displayDataFromBuffer();
        m_dataDisplay->setLineWrapMode(QPlainTextEdit::NoWrap);
        m_hexBytes = 0;
        m_displayHex = displayHex;
    } else {
        displayDataFromBuffer();
        m_dataDisplay->setLineWrapMode(QPlainTextEdit::WidgetWidth);
        m_displayHex = displayHex;
        // make sure new data arriving after
        // switching to hex output is being displayed
        // on a new line
        if (!m_previous_ended_with_nl) {
            displayData(QByteArray(1, '\n'));
        }
    }
}

/*!
 * \brief OutputTerminal::setDisplayCtrlCharacters
 * \param displayCtrlCharacters
 */
void DataDisplay::setDisplayCtrlCharacters(bool displayCtrlCharacters)
{
    m_displayCtrlCharacters = displayCtrlCharacters;
}

void DataDisplay::setLinebreakChar(const QString &chars)
{
    if (chars.size() > 0)
        m_linebreakChar = chars.data()[chars.size() - 1].toLatin1();
    else
        m_linebreakChar = '\n';
}

QTextDocument *DataDisplay::getTextDocument() { return m_dataDisplay->document(); }

/*!
 * \brief DataDisplay::find
 */
void DataDisplay::find(const QString &text, QTextDocument::FindFlags flags)
{
    bool found = m_dataDisplay->find(text, flags);
    m_searchPanel->setPatternFound(found);
}

/*!
 * \brief DataDisplay::startSearch
 */
void DataDisplay::startSearch() { m_searchPanel->showPanel(true); }

/*!
 * Setting up different formats for displaying
 * different sections of the data differently
 * \brief OutputTerminal::setupTextFormats
 */
void DataDisplay::setupTextFormats()
{
    // ToDo make this changeable via settings

    QTextCursor cursor = m_dataDisplay->textCursor();
    QTextCharFormat format = cursor.charFormat();
    QColor col = QColor(Qt::black);
    format.setForeground(col);
    QFont font;
    font.setFamily(font.defaultFamily());
    font.setPointSize(10);
    format.setFont(font);
    m_format_data = new QTextCharFormat(format);
    //    qDebug() << m_format_data->foreground();

    col = QColor(100, 100, 200);
    format.setForeground(col);
    m_dataDisplay->setTimeFormat(new QTextCharFormat(format));

    col = QColor(Qt::black);
    format.setForeground(col);
    font = QFont("Monospace");
    font.setStyleHint(QFont::Courier);
    font.setPointSize(10);
    //    font.setFixedPitch(true);
    //    font.setKerning(false);
    format.setFont(font);
    m_format_hex = new QTextCharFormat(format);

    col = QColor(100, 100, 100);
    format.setForeground(col);
    m_format_ascii = new QTextCharFormat(format);
}

/*!
 * Inserts a space between every <step> byte
 * abcdefg => a b c d e f g
 * \brief OutputTerminal::insertSpaces
 * \param data
 * \param step
 */
void DataDisplay::insertSpaces(QString &data, unsigned int step)
{
    for (unsigned int i = data.size() - step; i > 0; i -= step) {
        data.insert(i, ' ');
        if (i == (8 * step)) {
            data.insert(i, QStringLiteral("  "));
        }
    }
}

/*!
 * \brief OutputTerminal::formatHexData
 * \param inData
 * \return should the last line be redisplayed
 */
bool DataDisplay::formatHexData(const QByteArray &inData)
{

    QByteArray data;
    bool redisplay = false;

    // 16 bytes will be displayed on each line
    // if less have been displayed on the last round
    // add to the last line and redisplay
    int overflow = m_hexBytes % 16;
    if (overflow) {
        data = m_hexLeftOver.append(inData);
        m_hexBytes -= overflow;
        if (!m_data.isEmpty())
            m_data.removeLast();
        redisplay = true;
    } else {
        data = inData;
    }

    QStringList junks;
    int pos = 0;
    QByteArray junk;

    unsigned int junkSize = 0;
    while (pos < data.size()) {
        junk = data.mid(pos, 16);
        junkSize = junk.size();
        QString hexJunk = QString(junk.toHex());
        QString asciiText;
        for (char c : junk) {
            unsigned int b = c;
            if (b < 0x20) {
                b += 0x2400;
            } else if (0x7F <= b) {
                b = '.';
            }
            asciiText += QChar(b);
        }
        if (junkSize == 16)
            asciiText.append('\n');
        insertSpaces(hexJunk, 2);
        if (asciiText.size() > 8)
            asciiText.insert(8, QStringLiteral("  "));

        DisplayLine line;
        line.data = QString("%1 %2\t").arg(m_hexBytes, 8, 10, QChar('0')).arg(hexJunk, -50);
        line.trailer = QString(asciiText);
        if (!redisplay || pos > 0)
            m_timestamps->append(m_timestamp);
        m_data.append(line);
        pos += 16;
        m_hexBytes += junk.size();
    }
    if (junkSize < 16) {
        m_hexLeftOver = junk;
        m_previous_ended_with_nl = false;
    } else {
        m_previous_ended_with_nl = true;
    }

    return redisplay;
}

/* ****************************************************************************************************
 *
 *                  P R I V A T E
 *
 * *************************************************************************************************** */

/*!
 * \brief DataDisplayPrivate::DataDisplayPrivate
 * \param parent
 */
DataDisplayPrivate::DataDisplayPrivate(DataDisplay *parent)
    : QPlainTextEdit(parent)
    , m_timestampFormat(QStringLiteral("HH:mm:ss:zzz"))
    , m_time_width(0)
    , m_timeView(new TimeView(this))
{
    m_timestamps = new QVector<QTime>();
    connect(this, &QPlainTextEdit::updateRequest, this, &DataDisplayPrivate::updateTimeView);
}

/*!
 * overiden function from QPlainTextEdit::resizeEvent()
 * \brief DataDisplayPrivate::resizeEvent
 * \param event
 */
void DataDisplayPrivate::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);

    QRect cr = contentsRect();
    m_timeView->setGeometry(QRect(cr.left(), cr.top(), m_time_width, cr.height()));
}

/*!
 * Displaying the timestamps for each line in a seperate
 * viewport left of the data display
 * \brief DataDisplayPrivate::timeViewPaintEvent
 * \param event
 */
void DataDisplayPrivate::timeViewPaintEvent(QPaintEvent *event)
{
    QPainter painter(m_timeView);
    painter.fillRect(event->rect(), QColor(233, 233, 233));
    painter.setPen(m_format_time->foreground().color());
    painter.setFont(m_format_time->font());
    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = (int)blockBoundingGeometry(block).translated(contentOffset()).top();
    int bottom = top + (int)blockBoundingRect(block).height();

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            QString time;
            if (m_timestamps->length() > blockNumber) {
                time = m_timestamps->at(blockNumber).toString(m_timestampFormat);
            }
            painter.drawText(0, top, m_timeView->width(), fontMetrics().height(), Qt::AlignRight, time);
        }

        block = block.next();
        top = bottom;
        bottom = top + (int)blockBoundingRect(block).height();
        ++blockNumber;
    }
}

/*!
 * This function is invoked when the displays viewport has been scrolled
 * \brief DataDisplayPrivate::updateTimeView
 * \param rect
 * \param dy
 */
void DataDisplayPrivate::updateTimeView(const QRect &rect, int dy)
{
    if (dy)
        m_timeView->scroll(0, dy);
    else
        m_timeView->update(0, rect.y(), m_timeView->width(), rect.height());

    //    if (rect.contains(viewport()->rect()))
    //        setViewportMargins(m_prefix_width,0,0,0);
}

int DataDisplayPrivate::timeViewWidth() { return m_time_width; }

/*!
 * \brief OutputTerminal::setDisplayTime
 * \param displayTime
 */
void DataDisplayPrivate::setDisplayTime(bool displayTime)
{
    if (displayTime) {
        QFontMetrics *metric = new QFontMetrics(m_format_time->font());
        m_time_width = 3 + metric->width(QStringLiteral("00:00:00:000"));
    } else {
        m_time_width = 0;
    }
    setViewportMargins(m_time_width, 0, 0, 0);
}

QVector<QTime> *DataDisplayPrivate::timestamps() { return m_timestamps; }

void DataDisplayPrivate::setTimeFormat(QTextCharFormat *format_time) { m_format_time = format_time; }

/*!
 * \brief OutputTerminal::setTimestampFormat
 * \param timestampFormat
 */
void DataDisplayPrivate::setTimestampFormat(const QString &timestampFormat) { m_timestampFormat = timestampFormat; }
