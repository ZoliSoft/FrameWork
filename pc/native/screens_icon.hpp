#pragma once
// FrameWork's icon on the monitors' header: this PC's copy of native/framework.svg
// (framework-template.svg, installed beside the helper's folder by install-pc.sh), rendered once
// at start as a white mark. The face and background drop out, the other role colours are white, and any
// other colour shows by its brightness (framework/app_icon.py lists the roles).
#include "screens_chrome.hpp"
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QSvgRenderer>
#include <cmath>
#include <cstdio>

inline bool loadFrameworkIcon(const QString &path,float pixels) {
  QFile file(path);
  if(!file.open(QIODevice::ReadOnly)){std::fprintf(stderr,"Screens: FrameWork icon %s is missing\n",qPrintable(path));return false;}
  QString svg=QString::fromUtf8(file.readAll());
  svg.replace("#17283b","#000000",Qt::CaseInsensitive).replace("#30b9ff","#ffffff",Qt::CaseInsensitive)
     .replace("#9d66ff","#ffffff",Qt::CaseInsensitive).replace("#dfcaff","#ffffff",Qt::CaseInsensitive)
     .replace("#101c2b","#000000",Qt::CaseInsensitive);
  QSvgRenderer renderer(svg.toUtf8());
  if(!renderer.isValid()){std::fprintf(stderr,"Screens: FrameWork icon %s is not valid SVG\n",qPrintable(path));return false;}
  screens_paint::IconMark mark;
  mark.size=int(std::ceil(pixels))+2;
  QImage image(mark.size,mark.size,QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::transparent);
  {QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);
   renderer.render(&painter,QRectF(1,1,pixels,pixels));}
  mark.cover.resize(size_t(mark.size*mark.size));
  for(int y=0;y<mark.size;++y){
    const QRgb *line=reinterpret_cast<const QRgb*>(image.constScanLine(y));
    // Premultiplied: brightness already carries the coverage.
    for(int x=0;x<mark.size;++x)mark.cover[size_t(y*mark.size+x)]=
      std::clamp((0.2126f*qRed(line[x])+0.7152f*qGreen(line[x])+0.0722f*qBlue(line[x]))/255.f,0.f,1.f);
  }
  screens_paint::frameworkIcon()=std::move(mark);
  return true;
}
