#include "uvccamlib.h"

int errnoexit(const char *s)
{
    LOGE("%s error %d, %s", s, errno, strerror (errno));
    return ERROR_LOCAL;
}


int xioctl(int fd, int request, void *arg)
{
    int r;

    do r = ioctl (fd, request, arg);
    while (-1 == r && EINTR == errno);

    return r;
}


int queryVideoDevice(void){
    LOGI("queryVideoDevice");
    int select = -1;
    for(int i=0 ; i< 10 ; i++){
        sprintf(dev_name,"/dev/video%d",i);

        struct stat st;
        if (-1 == stat(dev_name, &st)) {
            LOGI("stat %s failed: errno=%d(%s)", dev_name, errno, strerror (errno));
            continue;
        }
        if (!S_ISCHR (st.st_mode)) {
            LOGI("%s is not a character device", dev_name);
            continue;
        }

        int fd = open(dev_name, O_RDWR | O_CLOEXEC);
        int open_errno = errno;
        LOGI("open %s fd=%d errno=%d(%s)", dev_name, fd,
             fd < 0 ? open_errno : 0, fd < 0 ? strerror (open_errno) : "success");
        if (fd < 0) {
            continue;
        }

        struct v4l2_capability cap;
        CLEAR (cap);
        if (-1 == xioctl(fd, VIDIOC_QUERYCAP, &cap)) {
            LOGE("VIDIOC_QUERYCAP %s failed: errno=%d(%s)", dev_name, errno, strerror (errno));
            close(fd);
            continue;
        }
        cap.bus_info[sizeof(cap.bus_info) - 1] = '\0';

        if (!(cap.capabilities & V4L2_CAP_VIDEO_CAPTURE)) {
            LOGI("%s is not a video capture node, capabilities=0x%08x", dev_name, cap.capabilities);
            close(fd);
            continue;
        }

        if (strstr((const char *)cap.bus_info, "usb")) {
            if (select < 0) {
                LOGI("Found a USB camera at %s", dev_name);
                select = i;
            } else {
                LOGI("%s is another USB capture node, skip it", dev_name);
            }
        } else {
            LOGI("%s is a video capture node, bus_info='%s'", dev_name, cap.bus_info);
        }

        close(fd);
    }
    return select;

}

int opendevice(int i)
{
    LOGI("opendevice %d", i);
    struct stat st;

    sprintf(dev_name,"/dev/video%d",i);

    if (-1 == stat (dev_name, &st)) {
        LOGE("Cannot identify '%s': %d, %s", dev_name, errno, strerror (errno));
        return ERROR_LOCAL;
    }

    if (!S_ISCHR (st.st_mode)) {
        LOGE("%s is no device", dev_name);
        return ERROR_LOCAL;
    }

    fd = open (dev_name, O_RDWR | O_NONBLOCK, 0);

    if (-1 == fd) {
        LOGE("Cannot open '%s': %d, %s", dev_name, errno, strerror (errno));
        return ERROR_LOCAL;
    }
    return SUCCESS_LOCAL;
}

int initdevice(void)
{
    struct v4l2_capability cap;
    struct v4l2_cropcap cropcap;
    struct v4l2_crop crop;
    struct v4l2_format fmt;
    unsigned int min;

    if (-1 == xioctl (fd, VIDIOC_QUERYCAP, &cap)) {
        if (EINVAL == errno) {
            LOGE("%s is no V4L2 device", dev_name);
            return ERROR_LOCAL;
        } else {
            return errnoexit ("VIDIOC_QUERYCAP");
        }
    }

    if (!(cap.capabilities & V4L2_CAP_VIDEO_CAPTURE)) {
        LOGE("%s is no video capture device", dev_name);
        return ERROR_LOCAL;
    }

    if (!(cap.capabilities & V4L2_CAP_STREAMING)) {
        LOGE("%s does not support streaming i/o", dev_name);
        return ERROR_LOCAL;
    }

    CLEAR (cropcap);

    cropcap.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    if (0 == xioctl (fd, VIDIOC_CROPCAP, &cropcap)) {
        crop.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        crop.c = cropcap.defrect;

        if (-1 == xioctl (fd, VIDIOC_S_CROP, &crop)) {
            switch (errno) {
                case EINVAL:
                    break;
                default:
                    break;
            }
        }
    } else {
    }

    CLEAR (fmt);

    fmt.type                = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    fmt.fmt.pix.width       = IMG_WIDTH;
    fmt.fmt.pix.height      = IMG_HEIGHT;

    fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
    fmt.fmt.pix.field       = V4L2_FIELD_ANY;

    if (-1 == xioctl (fd, VIDIOC_S_FMT, &fmt))
        return errnoexit ("VIDIOC_S_FMT");

    LOGI("negotiated format: %ux%u fourcc=0x%08x bytesperline=%u sizeimage=%u field=%d",
         fmt.fmt.pix.width, fmt.fmt.pix.height, fmt.fmt.pix.pixelformat,
         fmt.fmt.pix.bytesperline, fmt.fmt.pix.sizeimage, fmt.fmt.pix.field);

    current_pixelformat = fmt.fmt.pix.pixelformat;
    frame_width = fmt.fmt.pix.width;
    frame_height = fmt.fmt.pix.height;

    min = fmt.fmt.pix.width * 2;
    if (fmt.fmt.pix.bytesperline < min)
        fmt.fmt.pix.bytesperline = min;
    min = fmt.fmt.pix.bytesperline * fmt.fmt.pix.height;
    if (fmt.fmt.pix.sizeimage < min)
        fmt.fmt.pix.sizeimage = min;

    return initmmap ();

}

int initmmap(void)
{
    struct v4l2_requestbuffers req;

    CLEAR (req);

    req.count               = 4;
    req.type                = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory              = V4L2_MEMORY_MMAP;

    if (-1 == xioctl (fd, VIDIOC_REQBUFS, &req)) {
        if (EINVAL == errno) {
            LOGE("%s does not support memory mapping", dev_name);
            return ERROR_LOCAL;
        } else {
            return errnoexit ("VIDIOC_REQBUFS");
        }
    }

    if (req.count < 2) {
        LOGE("Insufficient buffer memory on %s", dev_name);
        return ERROR_LOCAL;
    }

    buffers = (struct buffer *) calloc (req.count, sizeof (*buffers));

    if (!buffers) {
        LOGE("Out of memory");
        return ERROR_LOCAL;
    }

    for (n_buffers = 0; n_buffers < req.count; ++n_buffers) {
        struct v4l2_buffer buf;

        CLEAR (buf);

        buf.type        = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory      = V4L2_MEMORY_MMAP;
        buf.index       = n_buffers;

        if (-1 == xioctl (fd, VIDIOC_QUERYBUF, &buf))
            return errnoexit ("VIDIOC_QUERYBUF");

        buffers[n_buffers].length = buf.length;
        buffers[n_buffers].start =
                mmap (NULL ,
                      buf.length,
                      PROT_READ | PROT_WRITE,
                      MAP_SHARED,
                      fd, buf.m.offset);

        if (MAP_FAILED == buffers[n_buffers].start)
            return errnoexit ("mmap");
    }

    return SUCCESS_LOCAL;
}

int startcapturing(void)
{
    unsigned int i;
    enum v4l2_buf_type type;

    for (i = 0; i < n_buffers; ++i) {
        struct v4l2_buffer buf;

        CLEAR (buf);

        buf.type        = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory      = V4L2_MEMORY_MMAP;
        buf.index       = i;

        if (-1 == xioctl (fd, VIDIOC_QBUF, &buf))
            return errnoexit ("VIDIOC_QBUF");
    }

    type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    if (-1 == xioctl (fd, VIDIOC_STREAMON, &type))
        return errnoexit ("VIDIOC_STREAMON");

    return SUCCESS_LOCAL;
}

int readframeonce(void)
{
    for (;;) {
        fd_set fds;
        struct timeval tv;
        int r;

        FD_ZERO (&fds);
        FD_SET (fd, &fds);

        tv.tv_sec = 2;
        tv.tv_usec = 0;

        r = select (fd + 1, &fds, NULL, NULL, &tv);

        if (-1 == r) {
            if (EINTR == errno)
                continue;

            return errnoexit ("select");
        }

        if (0 == r) {
            LOGE("select timeout");
            return ERROR_LOCAL;

        }

        if (readframe ()==1)
            break;

    }

    return SUCCESS_LOCAL;

}


void processimage (const void *p)
{
    yuyv422toABGRY((unsigned char *)p);
}

int readframe(void)
{

    struct v4l2_buffer buf;
    unsigned int i;

    CLEAR (buf);

    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;

    if (-1 == xioctl (fd, VIDIOC_DQBUF, &buf)) {
        switch (errno) {
            case EAGAIN:
                return 0;
            case EIO:
            default:
                return errnoexit ("VIDIOC_DQBUF");
        }
    }

    assert (buf.index < n_buffers);

    if (current_pixelformat == V4L2_PIX_FMT_MJPEG) {
        size_t used = buf.bytesused;
        if (used > jpeg_frame_capacity) {
            unsigned char *tmp = (unsigned char *) realloc (jpeg_frame, used);
            if (tmp != NULL) {
                jpeg_frame = tmp;
                jpeg_frame_capacity = used;
            }
        }
        if (jpeg_frame != NULL && used <= jpeg_frame_capacity && used > 0) {
            memcpy (jpeg_frame, buffers[buf.index].start, used);
            jpeg_frame_size = used;
        }
    } else {
        jpeg_frame_size = 0;
        processimage (buffers[buf.index].start);
    }

    if (-1 == xioctl (fd, VIDIOC_QBUF, &buf))
        return errnoexit ("VIDIOC_QBUF");

    return 1;
}

int stopcapturing(void)
{
    enum v4l2_buf_type type;

    type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    if (-1 == xioctl (fd, VIDIOC_STREAMOFF, &type))
        return errnoexit ("VIDIOC_STREAMOFF");

    return SUCCESS_LOCAL;

}

int uninitdevice(void)
{
    unsigned int i;

    for (i = 0; i < n_buffers; ++i)
        if (-1 == munmap (buffers[i].start, buffers[i].length))
            return errnoexit ("munmap");

    free (buffers);

    return SUCCESS_LOCAL;
}

int closedevice(void)
{
    if (-1 == close (fd)){
        fd = -1;
        return errnoexit ("close");
    }

    fd = -1;
    return SUCCESS_LOCAL;
}



void yuyv422toABGRY(unsigned char *src)
{

    int width=0;
    int height=0;

    width = IMG_WIDTH;
    height = IMG_HEIGHT;

    int frameSize =width*height*2;

    int i;

    if((!rgb || !ybuf)){
        return;
    }
    int *lrgb = NULL;
    int *lybuf = NULL;

    lrgb = &rgb[0];
    lybuf = &ybuf[0];

    if(yuv_tbl_ready==0){
        for(i=0 ; i<256 ; i++){
            y1192_tbl[i] = 1192*(i-16);
            if(y1192_tbl[i]<0){
                y1192_tbl[i]=0;
            }

            v1634_tbl[i] = 1634*(i-128);
            v833_tbl[i] = 833*(i-128);
            u400_tbl[i] = 400*(i-128);
            u2066_tbl[i] = 2066*(i-128);
        }
        yuv_tbl_ready=1;
    }

    for(i=0 ; i<frameSize ; i+=4){
        unsigned char y1, y2, u, v;
        y1 = src[i];
        u = src[i+1];
        y2 = src[i+2];
        v = src[i+3];

        int y1192_1=y1192_tbl[y1];
        int r1 = (y1192_1 + v1634_tbl[v])>>10;
        int g1 = (y1192_1 - v833_tbl[v] - u400_tbl[u])>>10;
        int b1 = (y1192_1 + u2066_tbl[u])>>10;

        int y1192_2=y1192_tbl[y2];
        int r2 = (y1192_2 + v1634_tbl[v])>>10;
        int g2 = (y1192_2 - v833_tbl[v] - u400_tbl[u])>>10;
        int b2 = (y1192_2 + u2066_tbl[u])>>10;

        r1 = r1>255 ? 255 : r1<0 ? 0 : r1;
        g1 = g1>255 ? 255 : g1<0 ? 0 : g1;
        b1 = b1>255 ? 255 : b1<0 ? 0 : b1;
        r2 = r2>255 ? 255 : r2<0 ? 0 : r2;
        g2 = g2>255 ? 255 : g2<0 ? 0 : g2;
        b2 = b2>255 ? 255 : b2<0 ? 0 : b2;

        *lrgb++ = 0xff000000 | b1<<16 | g1<<8 | r1;
        *lrgb++ = 0xff000000 | b2<<16 | g2<<8 | r2;

        if(lybuf!=NULL){
            *lybuf++ = y1;
            *lybuf++ = y2;
        }
    }

}


extern "C"
JNIEXPORT void JNICALL
Java_com_yuy_uvccamlib_CameraPreview_pixeltobmp( JNIEnv* env,jobject thiz,jobject bitmap){

    jboolean bo;


    AndroidBitmapInfo  info;
    void*              pixels;
    int                ret;
    int i;
    int *colors;

    int width=0;
    int height=0;

    if ((ret = AndroidBitmap_getInfo(env, bitmap, &info)) < 0) {
        LOGE("AndroidBitmap_getInfo() failed ! error=%d", ret);
        return;
    }

    width = info.width;
    height = info.height;

    if(!rgb || !ybuf) return;

    if (info.format != ANDROID_BITMAP_FORMAT_RGBA_8888) {
        LOGE("Bitmap format is not RGBA_8888 !");
        return;
    }

    if ((ret = AndroidBitmap_lockPixels(env, bitmap, &pixels)) < 0) {
        LOGE("AndroidBitmap_lockPixels() failed ! error=%d", ret);
    }

    colors = (int*)pixels;
    int *lrgb =NULL;
    lrgb = &rgb[0];

    for(i=0 ; i<width*height ; i++){
        *colors++ = *lrgb++;
    }

    AndroidBitmap_unlockPixels(env, bitmap);

}

extern "C"
JNIEXPORT jint JNICALL
Java_com_yuy_uvccamlib_CameraPreview_prepareCamera( JNIEnv* env,jobject thiz, jint videoid){

    int ret;
    LOGI("videoid = %d", videoid);
    if(videoid == -1){
        videoid = queryVideoDevice();
        if (videoid < 0) {
            LOGE("No available V4L2 USB camera found");
            return ERROR_LOCAL;
        }
    }

    ret = opendevice(videoid);

    if(ret != ERROR_LOCAL){
        ret = initdevice();
    }
    if(ret != ERROR_LOCAL){
        ret = startcapturing();

        if(ret != SUCCESS_LOCAL){
            stopcapturing();
            uninitdevice ();
            closedevice ();
            LOGE("device resetted");
        }

    }

    if(ret != ERROR_LOCAL){
        rgb = (int *)malloc(sizeof(int) * (IMG_WIDTH*IMG_HEIGHT));
        ybuf = (int *)malloc(sizeof(int) * (IMG_WIDTH*IMG_HEIGHT));
    }
    return ret;
}



extern "C"
JNIEXPORT void JNICALL
Java_com_yuy_uvccamlib_CameraPreview_processCamera( JNIEnv* env,
                                                           jobject thiz){

    readframeonce();
}

extern "C"
JNIEXPORT jbyteArray JNICALL
Java_com_yuy_uvccamlib_CameraPreview_getFrameData(JNIEnv* env,jobject thiz){
    if (jpeg_frame == NULL || jpeg_frame_size == 0) {
        return NULL;
    }

    jbyteArray array = env->NewByteArray(jpeg_frame_size);
    if (array == NULL) {
        return NULL;
    }
    env->SetByteArrayRegion(array, 0, jpeg_frame_size, (const jbyte *)jpeg_frame);
    return array;
}

extern "C"
JNIEXPORT jint JNICALL
Java_com_yuy_uvccamlib_CameraPreview_getFrameWidth(JNIEnv* env,jobject thiz){
    return frame_width;
}

extern "C"
JNIEXPORT jint JNICALL
Java_com_yuy_uvccamlib_CameraPreview_getFrameHeight(JNIEnv* env,jobject thiz){
    return frame_height;
}

extern "C"
JNIEXPORT void JNICALL
Java_com_yuy_uvccamlib_CameraPreview_stopCamera(JNIEnv* env,jobject thiz){

    stopcapturing ();

    uninitdevice ();

    closedevice ();

    if(rgb) free(rgb);
    if(ybuf) free(ybuf);

    if(jpeg_frame) free(jpeg_frame);
    jpeg_frame = NULL;
    jpeg_frame_size = 0;
    jpeg_frame_capacity = 0;

    fd = -1;

}

