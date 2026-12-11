#import <Foundation/Foundation.h>
#import <dispatch/dispatch.h>
#include "transport.h"

@interface ShipReleaseTransfer : NSObject <NSURLSessionDataDelegate> {
@public
    UpdateWrite writeBody;
    void *context;
    char *location;
    unsigned hops;
    BOOL accepted;
    dispatch_semaphore_t done;
}
@end

@implementation ShipReleaseTransfer
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)task willPerformHTTPRedirection:(NSHTTPURLResponse *)response
        newRequest:(NSURLRequest *)request completionHandler:(void (^)(NSURLRequest *))completion {
    BOOL follow = !location && ++hops <= 5 && [request.URL.scheme.lowercaseString isEqualToString:@"https"];
    completion(follow ? request : nil);
}
- (void)URLSession:(NSURLSession *)s dataTask:(NSURLSessionDataTask *)task didReceiveResponse:(NSURLResponse *)response
        completionHandler:(void (^)(NSURLSessionResponseDisposition))completion {
    NSHTTPURLResponse *http = (NSHTTPURLResponse *)response;
    if (location) {
        NSString *value = [http valueForHTTPHeaderField:@"Location"];
        accepted = http.statusCode >= 300 && http.statusCode < 400 && value &&
            [value getCString:location maxLength:UPDATE_LOCATION encoding:NSUTF8StringEncoding];
    } else accepted = http.statusCode == 200;
    completion(accepted ? NSURLSessionResponseAllow : NSURLSessionResponseCancel);
}
- (void)URLSession:(NSURLSession *)s dataTask:(NSURLSessionDataTask *)task didReceiveData:(NSData *)data {
    if (!accepted || location || !writeBody(context, data.bytes, data.length)) { accepted = NO; [task cancel]; }
}
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)task didCompleteWithError:(NSError *)error {
    if (error) accepted = NO;
    dispatch_semaphore_signal(done);
}
@end

bool ship_update_http(const char *path, UpdateWrite write, void *ctx, char *location)
{
    @autoreleasepool {
        ShipReleaseTransfer *delegate = [ShipReleaseTransfer new];
        delegate->writeBody = write; delegate->context = ctx; delegate->location = location;
        delegate->done = dispatch_semaphore_create(0);
        NSURLSessionConfiguration *config = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        config.timeoutIntervalForRequest = 15;
        config.timeoutIntervalForResource = 90;
        NSURLSession *session = [NSURLSession sessionWithConfiguration:config delegate:delegate delegateQueue:nil];
        NSURL *url = [NSURL URLWithString:[NSString stringWithFormat:@"%s%s", UPDATE_ORIGIN, path]];
        NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:url];
        request.HTTPMethod = location ? @"HEAD" : @"GET";
        [request setValue:@"Ship3out updater" forHTTPHeaderField:@"User-Agent"];
        [[session dataTaskWithRequest:request] resume];
        dispatch_semaphore_wait(delegate->done, DISPATCH_TIME_FOREVER);
        [session finishTasksAndInvalidate];
        return delegate->accepted;
    }
}
