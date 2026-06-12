#ifndef FACERECOGNITIONWORKER_H
#define FACERECOGNITIONWORKER_H

#include <QThread>
#include <QMutex>
#include <QImage>
#include <QMetaType>
#include <QString>
#include <QDebug>
#include <opencv2/opencv.hpp>

using namespace cv;
using namespace std;

Q_DECLARE_METATYPE(vector<Rect>)

class FaceRecognitionWorker : public QThread
{
    Q_OBJECT
public:
    explicit FaceRecognitionWorker(QObject *parent = nullptr);
    ~FaceRecognitionWorker();

    void setFrame(const QImage &frame);
    void setClassifierPath(const QString &path);
    void stopWorker();

signals:
    void resultReady(const QImage &processedFrame, int faceX, int faceY, int faceW, int faceH);
    void faceDetected(bool detected);
    // 接收识别结果
    void setRecognitionResult(const QString &userName);
protected:
    void run() override;

private slots:
    // 接收识别结果的槽函数
    void onRecognitionResult(const QString &userName);

private:
    QMutex m_mutex;
    QImage m_frame;
    bool m_isRunning;
    bool m_hasNewFrame;
    CascadeClassifier m_faceClassifier;
    vector<Rect> m_detectedFaces;
    QString userName;
    void detectFace(Mat &cvFrame);
};

#endif // FACERECOGNITIONWORKER_H
