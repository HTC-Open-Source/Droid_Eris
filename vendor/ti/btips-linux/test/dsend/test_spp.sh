#!/usr/bin/python
import os
import sys

def write_buf(num_bytes,num_cmds,with_reply):
    if with_reply:
        reply = "--print-reply"
    else:
        reply = ""

    cmd = "/data/dsend --system --dest=com.ti.btips %s --run-times=%d /com/ti/btips com.ti.btips.spp.WriteAsync byte:3 array:byte:" % (reply,num_cmds)

    cmd += "0x65," * (num_bytes - 1)
    cmd += "0x65\n"
    #os.system(cmd)
    a = file("result.txt","w+")
    a.write(cmd)
    a.close()
    os.system("adb push result.txt /data/result.sh")
    os.system("adb shell chmod 777 /data/result.sh")
    os.system("adb shell ./data/result.sh")


if __name__ == "__main__":
    if len(sys.argv) < 4:
        print "usage: %s <packet-size> <num of packets> <with-reply (1 or 0)>" % sys.argv[0]
    else:    
        write_buf(int(sys.argv[1]),int(sys.argv[2]),int(sys.argv[3]))

