#include "widget.h"
#include <QApplication>
#include <QMetaType>
int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    qRegisterMetaType<cv::Mat>("cv::Mat");
    qRegisterMetaType<vector<Rect>>("vector<Rect>");
    Widget w;
    w.show();

    return a.exec();
}
