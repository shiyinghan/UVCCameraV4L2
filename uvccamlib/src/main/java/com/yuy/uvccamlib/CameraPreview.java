package com.yuy.uvccamlib;

import android.annotation.SuppressLint;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Rect;
import android.location.GnssStatus;
import android.location.LocationManager;
import android.util.AttributeSet;
import android.util.Log;
import android.view.SurfaceHolder;
import android.view.SurfaceView;

import androidx.annotation.NonNull;

public class CameraPreview extends SurfaceView implements SurfaceHolder.Callback, Runnable {

	private static final boolean DEBUG = true;
	private static final String TAG="WebCam";
	protected Context context;
	private SurfaceHolder holder;
    Thread mainLoop = null;
	private Bitmap bmp=null;

	private boolean cameraExists=false;
	private boolean shouldStop=false;
	
	// -1: auto check
	// n: use /dev/video[n]
	private int cameraId=-1;

	// This definition also exists in ImageProc.h.
	// Webcam must support the resolution 640x480 with YUYV format. 
	static final int IMG_WIDTH=640;
	static final int IMG_HEIGHT=480;

	private int frameWidth=IMG_WIDTH;
	private int frameHeight=IMG_HEIGHT;

	// The following variables are used to draw camera images.
    private int winWidth=0;
    private int winHeight=0;
    private Rect rect;
    private int dw, dh;
    private float rate;

	private boolean isPreviewRotated = false;
	private boolean autoStartPreview = true;

    // JNI functions
    public native int prepareCamera(int videoid);
    public native void processCamera();
    public native byte[] getFrameData();
    public native int getFrameWidth();
    public native int getFrameHeight();
    public native void stopCamera();
    public native void pixeltobmp(Bitmap bitmap);
    static {
        System.loadLibrary("uvccamlib");
    }
    
	public CameraPreview(Context context) {
		super(context);
		this.context = context;
		if(DEBUG) Log.d(TAG,"CameraPreview constructed");
		setFocusable(true);
		
		holder = getHolder();
		holder.addCallback(this);
		holder.setType(SurfaceHolder.SURFACE_TYPE_NORMAL);	
	}

	public CameraPreview(Context context, AttributeSet attrs) {
		super(context, attrs);
		this.context = context;
		if(DEBUG) Log.d(TAG,"CameraPreview constructed");
		setFocusable(true);
		
		holder = getHolder();
		holder.addCallback(this);
		holder.setType(SurfaceHolder.SURFACE_TYPE_NORMAL);	
	}

	/**
	 * 设置旋转180
	 * @param rotated
	 */
	public void setPreviewRotated(boolean rotated) {
		this.isPreviewRotated = rotated;
	}

	public void setAutoStartPreview(boolean autoStart) {
		this.autoStartPreview = autoStart;
	}

	public void startPreview() {
		// 安全检查：Surface 还没准备好时不能启动预览线程
		if (bmp == null) {
			Log.e(TAG, "Surface is not ready, skip startPreview");
			return;
		}

		// 安全检查：如果线程已经在运行，就直接返回，防止重复启动
		if (mainLoop != null) {
			return;
		}

		// 核心逻辑：检查摄像头硬件是否已准备好
		if (!cameraExists) {
			// 如果未准备好（比如在 stopPreview 后），就重新进行准备
			if (prepareCamera(cameraId) != -1) {
				frameWidth = getFrameWidth();
				frameHeight = getFrameHeight();
				if (frameWidth <= 0 || frameHeight <= 0) {
					frameWidth = IMG_WIDTH;
					frameHeight = IMG_HEIGHT;
				}
				Log.i(TAG, "frame size: " + frameWidth + "x" + frameHeight);

				if (bmp == null || bmp.getWidth() != frameWidth || bmp.getHeight() != frameHeight) {
					if (bmp != null && !bmp.isRecycled()) {
						bmp.recycle();
					}
					bmp = Bitmap.createBitmap(frameWidth, frameHeight, Bitmap.Config.ARGB_8888);
				}
				cameraExists = true;
			} else {
				// 如果准备失败，记录错误并退出，不启动无效的线程
				Log.e(TAG, "Failed to prepare camera in startPreview");
				return;
			}
		}

		// 重置停止标志，并启动新的预览线程
		shouldStop = false;
		mainLoop = new Thread(this);
		mainLoop.start();
	}

	public void stopPreview() {
		if (mainLoop != null) {
			shouldStop = true;
			try {
				mainLoop.join(500);
			} catch (InterruptedException e) {
				Thread.currentThread().interrupt();
				e.printStackTrace();
			}
			mainLoop = null;
		}

		if (cameraExists) {
			stopCamera();
			cameraExists = false;
		}
	}
	
    @Override
    public void run() {
        while (cameraExists) {
        	// obtaining display area to draw a large image
        	if(winWidth==0){
        		winWidth=this.getWidth();
        		winHeight=this.getHeight();

        		float scale = Math.min((float)winWidth/frameWidth, (float)winHeight/frameHeight);
        		int scaledWidth = Math.max(1, Math.round(frameWidth*scale));
        		int scaledHeight = Math.max(1, Math.round(frameHeight*scale));
        		dw = (winWidth-scaledWidth)/2;
        		dh = (winHeight-scaledHeight)/2;
        		rate = scale;
        		rect = new Rect(dw,dh,dw+scaledWidth-1,dh+scaledHeight-1);
        	}

        	// obtaining a camera image (MJPG bytes or YUYV pixels are stored in JNI).
        	processCamera();

        	byte[] jpeg = getFrameData();
        	if (jpeg != null && jpeg.length > 0) {
        		Bitmap decoded = BitmapFactory.decodeByteArray(jpeg, 0, jpeg.length);
        		if (decoded != null) {
        			if (bmp != null && !bmp.isRecycled()) {
        				bmp.recycle();
        			}
        			bmp = decoded;
        		}
        	} else {
        		pixeltobmp(bmp);
        	}
        	
            Canvas canvas = getHolder().lockCanvas();
            if (canvas != null)
            {
				canvas.save();
				if (isPreviewRotated) {
					canvas.rotate(180, rect.centerX(), rect.centerY());
				}

            	// draw camera bmp on canvas
            	canvas.drawBitmap(bmp,null,rect,null);

				canvas.restore();

            	getHolder().unlockCanvasAndPost(canvas);
            }

            if (shouldStop) {
            	shouldStop = false;
            	break;
            }
        }
    }

	@Override
	public void surfaceCreated(SurfaceHolder holder) {
		if(DEBUG) Log.d(TAG, "surfaceCreated");
		if(bmp==null){
			bmp = Bitmap.createBitmap(IMG_WIDTH, IMG_HEIGHT, Bitmap.Config.ARGB_8888);
		}

		if (autoStartPreview) {
			startPreview();
		}
		

	}
	
	@Override
	public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
		if(DEBUG) Log.d(TAG, "surfaceChanged");
	}

	@Override
	public void surfaceDestroyed(SurfaceHolder holder) {
		if(DEBUG) Log.d(TAG, "surfaceDestroyed");
		stopPreview();
	}   


}
