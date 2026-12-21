#include "MacMicrophonePermission.h"

#import <AVFoundation/AVFoundation.h>
#import <dispatch/dispatch.h>

namespace reloaded::app
{
bool hasMacMicrophonePermission()
{
    return [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio] == AVAuthorizationStatusAuthorized;
}

void requestMacMicrophonePermission (std::function<void (bool)> completion)
{
    [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL granted)
    {
        // AVFoundation supplies the result on an arbitrary queue.
        dispatch_async (dispatch_get_main_queue(), ^{ completion (granted != NO); });
    }];
}
}
