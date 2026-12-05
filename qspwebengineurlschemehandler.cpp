#include "qspwebengineurlschemehandler.h"

#include <QBuffer>
#include <QUrl>
#include <QMimeDatabase>
#include <QMimeType>
#include <QFile>

#include "comtools.h"

QspWebEngineUrlSchemeHandler::QspWebEngineUrlSchemeHandler(QObject *parent) : QWebEngineUrlSchemeHandler(parent)
{

}

void QspWebEngineUrlSchemeHandler::requestStarted(QWebEngineUrlRequestJob *request)
{
    const QUrl url = request->requestUrl();
    QString url_str = url.toString();
    QBuffer *buffer = new QBuffer;
    connect(request, SIGNAL(destroyed()), buffer, SLOT(deleteLater()));

    buffer->open(QIODevice::WriteOnly);
    if(url_str.compare("qsp:" , Qt::CaseInsensitive) == 0 || url_str.compare("qsp:/" , Qt::CaseInsensitive) == 0)
    {
        if(m_isUseHtml)
        {
            QString replystr;
            replystr.append("<!DOCTYPE html>\n<html>\n<head>\n<meta charset=\"UTF-8\">\n<style>\nbody {\n");
            if(m_backColor.isValid())
                replystr.append(QString("background-color: %1;\n").arg(m_backColor.name()));
            if(m_fontColor.isValid())
                replystr.append(QString("color: %1;\n").arg(m_fontColor.name()));
            if(m_fontType == 1) //set in qsp
                replystr.append(QString("font-family: %1;\n").arg(m_font.family()));
            if(m_fontType == 2) //set by user
                replystr.append(QString("font-family: %1 !important;\n").arg(m_font.family()));
            if(m_sizeType == 1) //set in qsp
                replystr.append(QString("font-size: %1pt;\n").arg(m_font.pointSize()));
            if(m_sizeType == 2) //set by user
                replystr.append(QString("font-size: %1pt !important;\n").arg(m_font.pointSize()));
            if(!m_bmpBg.isEmpty())
                replystr.append(QString("background: url(%1) no-repeat center center fixed;\nbackground-size: cover;\n").arg(m_bmpBg));
            if(m_linkColor.isValid())
                replystr.append(QString("}\na:link {\ncolor: %1;\n").arg(m_linkColor.name()));
            replystr.append("}\n</style>\n");
            if(m_isCustomCSS)
                replystr.append("<link rel=\"stylesheet\" type=\"text/css\" href=\"custom.css\">\n");
            replystr.append("<script src=\"qrc:///qtwebchannel/qwebchannel.js\"></script>\n");
            replystr.append("<script type=\"text/javascript\"> \nvar qsp; \ndocument.addEventListener(\"DOMContentLoaded\", function () { \nnew QWebChannel(qt.webChannelTransport, function(channel) { \nqsp = channel.objects.qsp; \n}); \n});\n</script>\n");
            replystr.append(QString::fromUtf8(R"QQSPMEDIA(<script>
(function () {
    'use strict';
    if (window.__qqspMediaFragmentsV3) return;
    var states = new WeakMap(), sources = new WeakMap();
    var selector = 'video';
    window.__qqspMediaFragmentsV3 = {version:3, inspect:function(v){return states.get(v);}};
    function parse(raw) {
        var m = /^(.*?)\s*(?:#|%23)(?:t\s*=\s*)?(?:npt:)?(\d+(?:\.\d+)?)(?:\s*,\s*(\d+(?:\.\d+)?))?\s*$/i.exec(raw || '');
        if (!m || !m[1]) return null;
        var a=Number(m[2]), b=m[3]===undefined?Infinity:Number(m[3]);
        return isFinite(a) && b>a ? {clean:m[1].trim(),start:a,end:b}:null;
    }
    function read(el) {
        var raw=el.getAttribute('src'), old=sources.get(el), r=parse(raw);
        if (r) {
            sources.set(el,r);
            el.setAttribute('src',r.clean);
            return r;
        }
        if (old && raw===old.clean) return old;
        sources.delete(el); return null;
    }
    function clear(v) {
        var s=states.get(v);
        if (!s) return;
        clearInterval(s.timer); states.delete(v);
        if (s.loop) v.loop=true;
    }
    function play(v) {var p=v.play(); if(p && p.catch) p.catch(function(){});}
    function seek(v,t) {try {v.currentTime=t; return true;} catch(e){return false;}}
    function init(v,s) {
        if(s.ready || v.readyState<1 || !isFinite(v.duration)) return;
        if(s.range.start>=v.duration) {v.pause(); clear(v); return;}
        s.start=s.range.start; s.end=Math.min(s.range.end,v.duration);
        if (!seek(v,s.start)) return;
        s.ready=true;
        if (v.autoplay) play(v);
    }
    function refresh(v) {
        if (!v.isConnected) return;
        var direct=v.getAttribute('src'), r=null, changed=false;
        if (direct!==null) {r=read(v); changed=!!parse(direct);}
        else {
            var list=v.querySelectorAll('source[src]');
            // Support a selected source or the first source until selection is known.
            for(var i=0;i<list.length;i++) {
                var before=list[i].getAttribute('src'), rr=read(list[i]);
                if(parse(before)) changed=true;
                if(v.currentSrc && list[i].src===v.currentSrc.split('#')[0]) {r=rr; break;}
                if(i===0) r=rr;
            }
        }
        var old=states.get(v);
        // Explicit inline handlers take precedence; ordinary videos are never altered.
        if (!r) {if(old) clear(v); return;}
        if (old && old.range===r && !changed) {init(v,old); return;}
        if(old) clear(v);
        var s={range:r,loop:v.loop,ready:false,timer:0};
        states.set(v,s); v.loop=false;
        // Reload after stripping the fragment, even if a previous request completed.
        if(changed) v.load();
        s.timer=setInterval(function(){
            if(!v.isConnected || states.get(v)!==s){clearInterval(s.timer);return;}
            if(!s.ready){init(v,s);return;}
            if(v.seeking) return;
            if(v.currentTime>=s.end || v.ended){
                if(s.loop){seek(v,s.start);if(v.ended) play(v);}
                else if(!v.paused){v.pause();seek(v,s.end);}
            }
        },50);
        init(v,s);
    }
    function scan(n) {
        if(n.nodeType!==1 && n.nodeType!==9) return;
        if(n.matches && n.matches('video')) refresh(n);
        if(n.matches && n.matches('source')) {var v=n.closest('video');if(v)refresh(v);}
        var vs=n.querySelectorAll(selector);for(var i=0;i<vs.length;i++)refresh(vs[i]);
    }
    document.addEventListener('loadedmetadata',function(e){if(e.target.tagName==='VIDEO') refresh(e.target);},true);
    document.addEventListener('play',function(e){var v=e.target,s=states.get(v);if(s && s.ready && v.currentTime>=s.end)seek(v,s.start);},true);
    document.addEventListener('ended',function(e){var v=e.target,s=states.get(v);if(s && s.ready && s.loop){seek(v,s.start);play(v);}},true);
    new MutationObserver(function(records){records.forEach(function(r){
        if(r.type==='attributes') scan(r.target);
        else {if(r.target.tagName==='VIDEO')refresh(r.target);for(var i=0;i<r.addedNodes.length;i++)scan(r.addedNodes[i]);}
    });}).observe(document,{subtree:true,childList:true,attributes:true,attributeFilter:['src']});
    document.addEventListener('DOMContentLoaded',function(){scan(document);});
    window.addEventListener('pagehide',function(){var vs=document.querySelectorAll('video');for(var i=0;i<vs.length;i++)clear(vs[i]);});
})();</script>)QQSPMEDIA"));
            replystr.append(m_head);
            replystr.append("</head>\n<body>\n");
            replystr.append(m_text);
            replystr.append("</body>\n</html>");

            buffer->write(replystr.toUtf8());
            buffer->close();
            request->reply("text/html", buffer);
        }
        else
        {
            buffer->write(m_text.toUtf8());
            buffer->close();
            request->reply("text/plain; charset=utf-8", buffer);
        }
    }
    else
    {
        QString tmpurl = url_str.mid(5);
        if(tmpurl.contains('#') && !tmpurl.isEmpty())
        {
            tmpurl = tmpurl.split('#').at(0);
        }
        tmpurl = QByteArray::fromPercentEncoding(tmpurl.toUtf8());
        QString path = QSPTools::GetCaseInsensitiveFilePath(m_path, tmpurl);
        QMimeDatabase db;
        QMimeType type = db.mimeTypeForFile(m_path + path);
        QFile file( m_path + path );
        if(file.open(QIODevice::ReadOnly))
        {
            buffer->write(file.readAll());
        }
        buffer->close();
        file.close();
        request->reply(type.name().toUtf8(), buffer);
    }
}

void QspWebEngineUrlSchemeHandler::SetPlainText(const QString &text)
{
    m_isUseHtml = false;
    m_text= text;
}

void QspWebEngineUrlSchemeHandler::SetHtml(const QString &text)
{
    m_isUseHtml = true;
    m_text =text;
}

void QspWebEngineUrlSchemeHandler::SetGamePath(const QString &path)
{
    m_path = path;
}

void QspWebEngineUrlSchemeHandler::SetLinkColor(const QColor &color)
{
    m_linkColor = color;
}

void QspWebEngineUrlSchemeHandler::SetBackgroundColor(const QColor &color)
{
    m_backColor = color;
}

void QspWebEngineUrlSchemeHandler::SetForegroundColor(const QColor &color)
{
    m_fontColor = color;
}

void QspWebEngineUrlSchemeHandler::SetBackgroundImage(const QString &path)
{
    m_bmpBg = path;
}

void QspWebEngineUrlSchemeHandler::SetTextFont(const QFont &new_font)
{
    m_font = new_font;
}

void QspWebEngineUrlSchemeHandler::SetHead(const QString &head)
{
    m_head = head;
}

void QspWebEngineUrlSchemeHandler::SetFontType(const int fontType)
{
    m_fontType = fontType;
}

void QspWebEngineUrlSchemeHandler::SetSizeType(const int sizeType)
{
    m_sizeType = sizeType;
}

void QspWebEngineUrlSchemeHandler::SetCustomCSS(bool customCSS)
{
    m_isCustomCSS = customCSS;
}
