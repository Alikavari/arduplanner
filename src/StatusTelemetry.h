#pragma once
#include <QVariantMap>
#include <QStringList>
#include <QHash>
#include <QSet>
#include <QtEndian>
#include <ardupilotmega/mavlink.h>
#include <bit>
#include <cmath>
#include <cstring>

// Read-only diagnostic view, independent of the normalized HUD and safety data.
class StatusTelemetry {
public:
    struct Definition { mavlink_message_info_t info; double hz; const char *instance; const char *units; };
    static const auto &definitions() {
        static const Definition list[]={
#include "StatusSchema.inc"
        };
        return list;
    }
    const QVariantMap &data() const { return readings; }
    QStringList keys() const {
        // Keep the supported catalog stable as individual measurements expire.
        static const QStringList base=[] {
            QStringList result;
            for(const auto &d:definitions()) {
                const QString group=QString::fromLatin1(d.info.name).toLower();
                appendKeys(result,d,group+(d.instance[0]?QStringLiteral("[0]"):QString()));
            }
            return result;
        }();
        if(!catalogDirty)return catalog;
        QStringList result=base;
        for(auto it=groups.cbegin();it!=groups.cend();++it) result.append(it.value().keys);
        result.removeDuplicates();result.sort();catalog=result;catalogDirty=false;return catalog;
    }
    void reset(){readings.clear();groups.clear();catalogDirty=true;}
    void expire(qint64 now) {
        for(auto it=groups.begin();it!=groups.end();++it) {
            auto &g=it.value();
            if(g.live && !g.snapshot && now-g.last>6500) {
                for(const auto &key:g.keys) readings.remove(key);
                g.live=false;
            }
        }
    }
    void accept(const mavlink_message_t &m,qint64 now) {
        const Definition *d=nullptr;
        for(const auto &candidate:definitions())if(candidate.info.msgid==m.msgid){d=&candidate;break;}
        if(!d)return;
        const auto *entry=mavlink_get_msg_entry(m.msgid);
        if(!entry)return;
        // MAVLink2 legally trims trailing zero bytes, even in the middle of a scalar.
        // Never read the parser's checksum or previous packet bytes as payload.
        unsigned char payload[MAVLINK_MAX_PAYLOAD_LEN]{};
        std::memcpy(payload,_MAV_PAYLOAD(&m),qMin(int(m.len),int(entry->max_msg_len)));
        const bool v1=m.magic==MAVLINK_STX_MAVLINK1;
        QString prefix=QString::fromLatin1(d->info.name).toLower();
        if(d->instance[0]) {
            for(unsigned i=0;i<d->info.num_fields;++i) {
                const auto &f=d->info.fields[i];
                if(std::strcmp(f.name,d->instance)==0){prefix+=QStringLiteral("[%1]").arg(number(f.type,payload+f.wire_offset));break;}
            }
        }
        if(m.msgid==MAVLINK_MSG_ID_NAMED_VALUE_FLOAT || m.msgid==MAVLINK_MSG_ID_NAMED_VALUE_INT) {
            for(unsigned i=0;i<d->info.num_fields;++i){
                const auto &f=d->info.fields[i];
                if(std::strcmp(f.name,"name")==0){
                    QString name=chars(payload+f.wire_offset,f.array_length);
                    for(qsizetype j=0;j<name.size();++j){const QChar c=name.at(j);if(!c.isLetterOrNumber()&&c!='_'&&c!='-')name[j]=QChar('_');}
                    if(name.isEmpty())return;
                    prefix+=QStringLiteral("[%1]").arg(name);break;
                }
            }
        }
        if(!groups.contains(prefix)&&groups.size()>=256)return; // Bound arbitrary instance/name growth.
        auto &g=groups[prefix];
        if(g.keys.isEmpty()){appendKeys(g.keys,*d,prefix);catalogDirty=true;}
        g.last=now;g.live=true;g.snapshot=d->hz<0;
        const auto units=QString::fromLatin1(d->units).split(';');
        for(unsigned i=0;i<d->info.num_fields;++i){
            const auto &f=d->info.fields[i];
            const QString key=prefix+'.'+QString::fromLatin1(f.name);
            QString unit;
            const QString match=QString::fromLatin1(f.name)+'=';
            for(const auto &u:units)if(u.startsWith(match)){unit=u.mid(match.size());break;}
            const unsigned size=width(f.type);
            if(!size)continue;
            const unsigned count=f.array_length?f.array_length:1;
            if(f.wire_offset+size*count>entry->max_msg_len)continue;
            // V1 does not carry extension fields. V2 zeros are wire values, not
            // proof of sensor availability; protocol-specific sentinels stay raw.
            if(v1&&f.wire_offset>=entry->min_msg_len){
                if(f.array_length&&f.type!=MAVLINK_TYPE_CHAR)for(unsigned j=0;j<count;++j)readings.remove(element(key,j));
                else readings.remove(key);
                continue;
            }
            if(f.type==MAVLINK_TYPE_CHAR&&f.array_length){readings.insert(key,chars(payload+f.wire_offset,count));continue;}
            for(unsigned j=0;j<count;++j){
                const QString k=f.array_length?element(key,j):key;
                QString value=number(f.type,payload+f.wire_offset+j*size);
                if(!unit.isEmpty()&&value!=QStringLiteral("NaN")&&value!=QStringLiteral("Inf")&&value!=QStringLiteral("-Inf"))value+=' '+unit;
                readings.insert(k,value);
            }
        }
    }
private:
    struct Group { QStringList keys; qint64 last=0; bool live=false,snapshot=false; };
    QVariantMap readings;
    mutable QStringList catalog;
    mutable bool catalogDirty=true;
    QHash<QString,Group> groups;
    static QString element(const QString &key,unsigned i){return key+QStringLiteral("[%1]").arg(i);}
    static void appendKeys(QStringList &out,const Definition &d,const QString &prefix){
        for(unsigned i=0;i<d.info.num_fields;++i){const auto &f=d.info.fields[i];
            const QString key=prefix+'.'+QString::fromLatin1(f.name);
            if(f.array_length&&f.type!=MAVLINK_TYPE_CHAR)for(unsigned j=0;j<f.array_length;++j)out.append(element(key,j));
            else out.append(key);
        }
    }
    static unsigned width(mavlink_message_type_t t){switch(t){
        case MAVLINK_TYPE_CHAR:case MAVLINK_TYPE_UINT8_T:case MAVLINK_TYPE_INT8_T:return 1;
        case MAVLINK_TYPE_UINT16_T:case MAVLINK_TYPE_INT16_T:return 2;
        case MAVLINK_TYPE_UINT32_T:case MAVLINK_TYPE_INT32_T:case MAVLINK_TYPE_FLOAT:return 4;
        case MAVLINK_TYPE_UINT64_T:case MAVLINK_TYPE_INT64_T:case MAVLINK_TYPE_DOUBLE:return 8;
        default:return 0;}}
    static QString chars(const unsigned char *p,unsigned n){unsigned len=0;while(len<n&&p[len])++len;return QString::fromLatin1(reinterpret_cast<const char*>(p),int(len));}
    static QString real(double x,int precision){return std::isnan(x)?QStringLiteral("NaN"):!std::isfinite(x)?(x<0?QStringLiteral("-Inf"):QStringLiteral("Inf")):QString::number(x,'g',precision);}
    static QString number(mavlink_message_type_t t,const unsigned char *p){switch(t){
        case MAVLINK_TYPE_CHAR:case MAVLINK_TYPE_UINT8_T:return QString::number(unsigned(*p));
        case MAVLINK_TYPE_INT8_T:return QString::number(int(std::bit_cast<qint8>(*p)));
        case MAVLINK_TYPE_UINT16_T:return QString::number(qFromLittleEndian<quint16>(p));
        case MAVLINK_TYPE_INT16_T:return QString::number(qFromLittleEndian<qint16>(p));
        case MAVLINK_TYPE_UINT32_T:return QString::number(qFromLittleEndian<quint32>(p));
        case MAVLINK_TYPE_INT32_T:return QString::number(qFromLittleEndian<qint32>(p));
        case MAVLINK_TYPE_UINT64_T:return QString::number(qFromLittleEndian<quint64>(p));
        case MAVLINK_TYPE_INT64_T:return QString::number(qFromLittleEndian<qint64>(p));
        case MAVLINK_TYPE_FLOAT:return real(std::bit_cast<float>(qFromLittleEndian<quint32>(p)),9);
        case MAVLINK_TYPE_DOUBLE:return real(std::bit_cast<double>(qFromLittleEndian<quint64>(p)),17);
        default:return QString();}}
};
