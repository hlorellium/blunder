// Look up only the requested charts. Paths stay local. The main thread starts and polls one batch.
#import <Foundation/Foundation.h>

static NSString *matchLyrics(NSArray *records, NSString *title, NSString *artist) {
    for (id row in records) {
        if (![row isKindOfClass:NSDictionary.class]) continue;
        NSString *name=row[@"trackName"], *who=row[@"artistName"], *lrc=row[@"syncedLyrics"];
        if (![name isKindOfClass:NSString.class] || ![who isKindOfClass:NSString.class] ||
            ![lrc isKindOfClass:NSString.class] || !lrc.length) continue;
        if ([name caseInsensitiveCompare:title] || [who caseInsensitiveCompare:artist]) continue;
        if ([lrc rangeOfString:@"\\[[0-9]+:[0-9]{2}(\\.[0-9]+)?\\]\\s*[^\\s\\[]" options:NSRegularExpressionSearch].location != NSNotFound)
            return [NSString stringWithFormat:@"[ti:%@]\n[ar:%@]\n%@\n",title,artist,lrc];
    }
    return nil;
}

// Called serially on a worker queue. 1 saved, 0 no synced match, -1 request or disk error.
static int fetchLyrics(NSDictionary *chart) {
    NSString *title=chart[@"title"], *artist=chart[@"artist"];
    NSCharacterSet *safe=NSCharacterSet.alphanumericCharacterSet;
    NSString *url=[NSString stringWithFormat:@"https://lrclib.net/api/search?track_name=%@&artist_name=%@",
        [title stringByAddingPercentEncodingWithAllowedCharacters:safe],
        [artist stringByAddingPercentEncodingWithAllowedCharacters:safe]];
    NSMutableURLRequest *request=[NSMutableURLRequest requestWithURL:[NSURL URLWithString:url]];
    request.timeoutInterval=15;
    [request setValue:@"Blunder/0.1 (local guitar practice)" forHTTPHeaderField:@"User-Agent"];
    dispatch_semaphore_t done=dispatch_semaphore_create(0);
    __block int result=-1;
    [[NSURLSession.sharedSession dataTaskWithRequest:request completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
        if (!error && [(NSHTTPURLResponse *)response statusCode]==200 && data.length) {
            id rows=[NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
            if ([rows isKindOfClass:NSArray.class]) {
                NSString *lrc=matchLyrics(rows,title,artist);
                if (!lrc) result=0;
                else if ([[lrc dataUsingEncoding:NSUTF8StringEncoding] writeToFile:chart[@"path"]
                        options:NSDataWritingWithoutOverwriting error:nil]) result=1;
            }
        }
        dispatch_semaphore_signal(done);
    }] resume];
    dispatch_semaphore_wait(done,DISPATCH_TIME_FOREVER);
    return result;
}

static NSString *summary;
void blunder_lyrics_start(const uint8_t *bytes, uint64_t count) {
    NSData *data=[NSData dataWithBytes:bytes length:count];
    summary=nil;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0), ^{
        NSArray *charts=[NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
        int saved=0, missing=0, errors=0;
        for (NSDictionary *chart in charts) {
            if (saved+missing+errors) [NSThread sleepForTimeInterval:0.4];
            int result=fetchLyrics(chart);
            if (result==1) saved++;
            else if (!result) missing++;
            else errors++;
        }
        dispatch_async(dispatch_get_main_queue(), ^{
            summary=[NSString stringWithFormat:@"Lyrics saved for %d. No synced match for %d. Errors: %d.",saved,missing,errors];
        });
    });
}

uint64_t blunder_lyrics_poll(uint8_t *out, uint64_t room) {
    if (!summary) return 0;
    NSData *data=[summary dataUsingEncoding:NSUTF8StringEncoding];
    uint64_t n=MIN(room,data.length);
    memcpy(out,data.bytes,n);
    summary=nil;
    return n;
}
