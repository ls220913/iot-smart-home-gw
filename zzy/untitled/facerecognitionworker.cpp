#include "facerecognitionworker.h"

FaceRecognitionWorker::FaceRecognitionWorker(QObject *parent)
    : QThread(parent)
    , m_isRunning(false)
    , m_hasNewFrame(false)
    , userName("")
{
    connect(this, &FaceRecognitionWorker::setRecognitionResult,
            this, &FaceRecognitionWorker::onRecognitionResult,
            Qt::QueuedConnection);
}

FaceRecognitionWorker::~FaceRecognitionWorker()
{
    stopWorker();
    wait();
}

void FaceRecognitionWorker::setFrame(const QImage &frame)
{
    QMutexLocker locker(&m_mutex);
    m_frame = frame;
    m_hasNewFrame = true;
}

void FaceRecognitionWorker::setClassifierPath(const QString &path)
{
    if(!m_faceClassifier.load(path.toStdString())){
        qDebug()<<"[FaceRecognitionWorker] 识别模型加载失败....";
    } else {
        qDebug()<<"[FaceRecognitionWorker] 识别模型加载成功！";
    }
}

void FaceRecognitionWorker::stopWorker()
{
    QMutexLocker locker(&m_mutex);
    m_isRunning = false;
}

void FaceRecognitionWorker::onRecognitionResult(const QString &userName)
{
    QMutexLocker locker(&m_mutex);
    this->userName = userName;
}

void FaceRecognitionWorker::run()
{
    m_isRunning = true;
    while (m_isRunning) {
        QImage frame;
        bool hasNewFrame = false;

        {
            QMutexLocker locker(&m_mutex);
            if (m_hasNewFrame) {
                frame = m_frame;
                m_hasNewFrame = false;
                hasNewFrame = true;
            }
        }

        if (hasNewFrame && !frame.isNull()) {
            Mat cvFrame = Mat(frame.height(), frame.width(), CV_8UC3, frame.bits(), frame.bytesPerLine());
            cvtColor(cvFrame, cvFrame, COLOR_RGB2BGR);

            detectFace(cvFrame);
            QString showName;
            {
                QMutexLocker locker(&m_mutex);
                showName = userName;
            }

            // 绘制人脸框和识别结果
            int faceX = -1, faceY = -1, faceW = -1, faceH = -1;
            if(!m_detectedFaces.empty()){
                Rect faceRect = m_detectedFaces[0];
                faceX = faceRect.x;
                faceY = faceRect.y;
                faceW = faceRect.width;
                faceH = faceRect.height;

                // 绘制红色人脸框
                rectangle(cvFrame, faceRect, Scalar(0, 0, 255), 3);

                // 绘制识别结果
                if(!showName.isEmpty()){
                    Point textPos = faceRect.tl() - Point(0, 20);
                    putText(cvFrame, showName.toStdString(), textPos,
                            FONT_HERSHEY_SIMPLEX, 0.8, Scalar(0, 255, 0), 2);
                }
            }
            cvtColor(cvFrame, cvFrame, COLOR_BGR2RGB);
            QImage processedFrame(cvFrame.data, cvFrame.cols, cvFrame.rows, cvFrame.step, QImage::Format_RGB888);
            processedFrame = processedFrame.copy();
            emit resultReady(processedFrame, faceX, faceY, faceW, faceH);
            emit faceDetected(!m_detectedFaces.empty());
        } else {
            msleep(10);
        }
    }
}

void FaceRecognitionWorker::detectFace(Mat &cvFrame)
{
    m_detectedFaces.clear();
    Mat grayFrame;
    cvtColor(cvFrame, grayFrame, COLOR_BGR2GRAY);

    m_faceClassifier.detectMultiScale(
        grayFrame,
        m_detectedFaces,
        1.1,
        5,
        0,
        Size(80, 80),
        Size(300, 300)
    );
}
