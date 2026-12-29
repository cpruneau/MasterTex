#include "Project.h"
#include "Restructure.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <cstdio>
#include <random>
using namespace Restructure;
static QByteArray snap(const QString &r,bool names=true){ QStringList f; QDirIterator it(r,QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot|QDir::Hidden,QDirIterator::Subdirectories);
 while(it.hasNext()){QString p=it.next(); if(!p.contains("/.mastertex")) f<<p;} f.sort(); QCryptographicHash h(QCryptographicHash::Sha256);
 for(auto&p:f){h.addData(p.toUtf8()); if(QFileInfo(p).isFile()){QFile q(p);q.open(QIODevice::ReadOnly);h.addData(q.readAll());}} return h.result().toHex();}
static int errs(const ProjectData&d){int n=0;for(auto&i:d.issues)if(i.severity!=Severity::Info)++n;return n;}
static int nuse(const QHash<QString,QVector<SourceLoc>>&h){int n=0;for(auto&v:h)n+=v.size();return n;}
int main(int c,char**v){ qputenv("QT_QPA_PLATFORM","offscreen"); QApplication a(c,v); QApplication::setOrganizationName("bench"); QApplication::setApplicationName("bench");
 QString m=QFileInfo(v[1]).absoluteFilePath(), root=QFileInfo(m).absolutePath(); int trials=atoi(v[2]);
 std::vector<double> t; ProjectData d; for(int i=0;i<7;++i){QElapsedTimer e;e.start();d=Project::parse(m);t.push_back(e.nsecsElapsed()/1e6);} std::sort(t.begin(),t.end());
 qint64 by=0,ln=0; for(auto&f:d.files){QFile q(f);q.open(QIODevice::ReadOnly);auto b=q.readAll();by+=b.size();ln+=b.count('\n');}
 printf("files %lld MB %.3f lines %lld labels %lld refs %d cites %d warn %d parse_ms median %.2f min %.2f max %.2f\n",(long long)d.files.size(),by/1e6,(long long)ln,(long long)d.labels.size(),nuse(d.refs),nuse(d.cites),errs(d),t[3],t[0],t[6]);
 if(!trials) return 0;
 std::mt19937 g(7); int done=0,exact=0,clean=0,planerr=0,applyfail=0; std::vector<double> tp,ta,tu; const QByteArray before=snap(root); int e0=errs(d), l0=d.labels.size(), r0=nuse(d.refs);
 int filesTouched=0;
 for(int k=0;k<trials;++k){ QElapsedTimer e;e.start(); Model md=build(m); Tree tr=originalTree(md);
  std::vector<int> ch,se; for(auto&n:md.nodes){ if(!isMovable(n)||n.kind!=Kind::Unit)continue; if(n.level==1)ch.push_back(n.id); else if(n.level==2)se.push_back(n.id);}
  auto pick=[&](std::vector<int>&x){return x[g()%x.size()];};
  int kind=k%4, id=-1,to=-1; // 0 section->other chapter, 1 reorder chapter, 2 promote section, 3 demote chapter
  if(kind==0){id=pick(se);to=pick(ch);} if(kind==1){id=pick(ch);to=md.nodes[id].parent;} if(kind==2){id=pick(se);to=md.nodes[pick(ch)].parent;} if(kind==3){id=pick(ch);do to=pick(ch);while(to==id);}
  tr[md.nodes[id].parent].removeAll(id); auto&L=tr[to]; L.insert(L.isEmpty()?0:g()%(L.size()+1),id);
  Plan p=makePlan(md,tr,true,Layout::Master); tp.push_back(e.nsecsElapsed()/1e6);
  if(!p.errors.isEmpty()){++planerr; if(planerr<4)printf("planerr kind %d: %s\n",kind,qPrintable(p.errors.first())); continue;} if(p.isEmpty())continue;
  e.restart(); Result r=apply(md,p,false); ta.push_back(e.nsecsElapsed()/1e6); if(!r.ok){++applyfail;printf("apply: %s\n",qPrintable(r.error)); if(snap(root)!=before){puts("NOT ROLLED BACK");return 1;} continue;}
  ++done; filesTouched+=r.changedFiles.size(); ProjectData q=Project::parse(m); bool ok=errs(q)==e0&&q.labels.size()==l0&&nuse(q.refs)==r0&&q.files.size()==d.files.size(); clean+=ok;
  if(!ok) printf("post-check differs kind %d: errs %d/%d labels %lld/%d files %lld/%lld %s\n",kind,errs(q),e0,(long long)q.labels.size(),l0,(long long)q.files.size(),(long long)d.files.size(), q.issues.isEmpty()?"":qPrintable(q.issues.first().message));
  e.restart(); Result u=undo(r.journalDir); tu.push_back(e.nsecsElapsed()/1e6); bool same=u.ok&&snap(root)==before; exact+=same; if(!same){printf("UNDO not exact kind %d: %s\n",kind,qPrintable(u.error)); return 1;}
 }
 auto med=[](std::vector<double>x){if(x.empty())return 0.;std::sort(x.begin(),x.end());return x[x.size()/2];};
 printf("trials %d applied %d planerr %d applyfail %d modelclean %d undoexact %d avgtextfiles %.1f plan_ms %.1f apply_ms %.1f undo_ms %.1f\n",trials,done,planerr,applyfail,clean,exact,done?double(filesTouched)/done:0,med(tp),med(ta),med(tu)); }
