#pragma once

#include <cstdlib>

// 跨平台 GLUT 头：
//   macOS  -> <GLUT/glut.h>
//   Windows -> 优先 freeglut 的 <GL/freeglut.h> / <GL/glut.h>，
//              否则用仓库自带的课程 32 位 GLUT（third_party/glut/INCLUDE/GLUT.H）
//   Linux  -> 优先 <GL/glut.h>，否则课程自带 <GLUT.H>
#if defined(__APPLE__)
#  include <GLUT/glut.h>
#elif defined(_WIN32)
#  if defined(__has_include)
#    if __has_include(<GL/freeglut.h>)
#      include <GL/freeglut.h>
#    elif __has_include(<GL/glut.h>)
#      include <GL/glut.h>
#    else
// 用相对路径，避免被本目录的 GLUT.H 兼容 shim 抢先匹配
#      include "third_party/glut/INCLUDE/GLUT.H"
#    endif
#  else
#    include "third_party/glut/INCLUDE/GLUT.H"
#  endif
#else
#  if defined(__has_include)
#    if __has_include(<GL/glut.h>)
#      include <GL/glut.h>
#    elif __has_include(<GLUT.H>)
#      include <GLUT.H>
#    elif __has_include(<glut.h>)
#      include <glut.h>
#    else
#      include <GL/glut.h>
#    endif
#  else
#    include <GL/glut.h>
#  endif
#endif
