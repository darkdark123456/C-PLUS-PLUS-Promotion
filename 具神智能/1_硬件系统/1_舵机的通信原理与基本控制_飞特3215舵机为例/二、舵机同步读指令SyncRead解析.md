#### 教程二、舵机Sync Read 同步读指令解析，读取多个舵机状态信息

```markdown
##### note: 对于不同型号的舵机，进行同步读取即同步读取多个舵机的状态信息步骤是相似的，此教程的初衷是通过一种同步电机的读取，会一类多个电机同步状态实时读取，希望此教程能帮助那些转行的人。此教程的前提是必须有c/c++基础，能看懂基本的寄存器是如何存储16进制数据。

**程序示例与下图中的示例有所不同，程序示例中只从舵机1 舵机2 同步读取了位置信息和速度信息，根据内存地址表，参数只占了4个字节。而图中还读取了其他状态信息，共8个字节。**
```

![](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261125203122092.png)

##### 预备 **同步读取前的准备**

```c++
**进行舵机出厂时的ID修改，并写入EPROM中。否则可能会竞争TTL总线带来读取冲突。如果要进行多个舵机的ID修改，请根据此程序设置一个处理脚本，类似于intchangeID(char* arg,char** args);然后使用命令行进行舵机ID设置。
```

```c++
/*
 * SetID.cpp —— 修改单个舵机的 ID（解锁 EEPROM、回读校验、重新上锁）
 */
#include "changeID.h"

int changeID()
{

    // const char *port = argv[1];
    // int baud = atoi(argv[2]);
    // u8 oldID = (u8)atoi(argv[3]);
    // u8 newID = (u8)atoi(argv[4]);


    const char *port = "/dev/ttyACM0";
    int baud = 1000000;
    u8 oldID = 1;
    u8 newID = 2;
    



    printf("serial:%s  baud:%d  %d -> %d\n", port, baud, (int)oldID, (int)newID);

    SMS_STS sms_sts;
    if(!sms_sts.begin(baud, port)){
        printf("串口打开失败!\n");
        return -1;
    }
    sms_sts.IOTimeOut = 50;

    // 1. 旧 ID 必须在线
    if(sms_sts.Ping(oldID) < 0){
        printf("旧 ID %d 无应答 (err=%d)，先确认波特率和接线\n", (int)oldID, sms_sts.getLastError());
        return -1;
    }
    printf("1) 旧 ID %d 在线\n", (int)oldID);

    // 2. 解锁 EEPROM，否则 ID 掉电不保存
    if(!sms_sts.unLockEprom(oldID)){
        printf("2) 解锁 EEPROM 失败 (err=%d)\n", sms_sts.getLastError());
        return -1;
    }
    printf("2) EEPROM 已解锁\n");

    // 3. 写新 ID（SMS_STS_ID = 地址 0x05）
    if(!sms_sts.writeByte(oldID, SMS_STS_ID, newID)){
        printf("3) 写 ID 失败 (err=%d)\n", sms_sts.getLastError());
        return -1;
    }
    usleep(50000);
    printf("3) 已写入 ID=%d\n", (int)newID);

    // 4. 上锁（用新 ID 发）
    if(!sms_sts.LockEprom(newID)) printf("4) 上锁失败，不影响 ID\n");
    else printf("4) EEPROM 已上锁\n");

    // 5. 回读校验
    int back = sms_sts.readByte(newID, SMS_STS_ID);
    if(back == (int)newID){
        printf("5) 回读确认 ID=%d，成功\n", back);
        printf("\n请断电重启舵机，再用 ID %d 测试\n", back);
    }else{
        printf("5) 回读失败 (读到 %d)：ID 没写进去\n", back);
        printf("   检查：波特率是否与舵机一致、是否解锁 EEPROM、是否只接了这一只\n");
        if(sms_sts.readByte(oldID, SMS_STS_ID) == (int)oldID)
            printf("   舵机现在仍然是 ID %d\n", (int)oldID);
    }
    return 1;
}
```



##### 预备 明确厂商的舵机型号、内存地址表、指令集

```markdown
这里以ft3215为例，内存地址表，支持的指令集如下
```

![image-20261125203049266](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261125203049266.png)

![](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261125203116814.png)

![](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261125203034274.png)

##### 1 设置电机参数

```c++
/*
同步读指令，回读ID1与ID2两个舵机的位置与速度信息
*/

#include <iostream>
#include "SCServo.h"
#include "changeID.h"


// 定义总线
// 这里不注重解析类的实现细节
// 只注重同步读取的细节
SMS_STS sms_sts;

// 舵机的个数 这里只级联两个舵机
u8 ID[] = {1,2};

 //参数字节帧的大小 其中位置信息2字节 速度信息2字节
u8 rxPacket[4]; 

//解析的位置信息 2字节
int16_t Position;

//解析的速度信息  2字节
int16_t Speed;   
```

2 设置串口的编号和波特率

```c++
opt.c_cflag |= CREAD;
    curopt.c_cflag |= CLOCAL;//disable modem statuc check
    cfmakeraw(&curopt);//make raw mode
    curopt.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    if(tcsetattr(fd, TCSANOW, &curopt) == 0){
        return true;
    }else{
		perror("tcsetattr:");
		return false;
	}
}
```

3 根据某种算法设置read读取buf的size

```c++
// 根据舵机个数和参数个数创建read buffer
sms_sts.syncReadBegin(sizeof(ID), sizeof(rxPacket), 5);//10*10*2=200us<5ms
```

```c++
void SCS::syncReadBegin(u8 IDN, u8 rxLen, u32 TimeOut)
{
	// 当级联的舵机数目为2、读取位置和速度信息
    // IDN=2,rxLen=4
    // syncReadRxBuffMax=20
	syncReadRxBuffMax = IDN*(rxLen+6);
	
    // 创建读buf
	syncReadRxBuff = new u8[syncReadRxBuffMax];
    
    // 设置读取超时等待5ms
	syncTimeOut = TimeOut;
}
```

##### 2 同步指令数据帧发送

![image-20261125221036789](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261125221036789.png)

![image-20261125212006207](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261125212006207.png)

```c++
		// 同步读指令包发送
		// 同时启用read读取舵机返回信息
		// ID 舵机的序号
		// 舵机序号占用的字节
		// 数据起始地址 0x38
		// 读取参数占用字节
sms_sts.syncReadPacketTx(ID, sizeof(ID), SMS_STS_PRESENT_POSITION_L, sizeof(rxPacket));
		
```

```c++
//数据帧发送步骤

// sync read 读取两个级联舵机时的数据帧格式
/*

字头   ID   有效数据长度 指令   参数  校验和
0xff  0xfe  0x06      0x82   0x38  1B   
0xff                         0x04 
                             0x01
                             0x02 


**/
int	SCS::syncReadPacketTx(u8 ID[], u8 IDN, u8 MemAddr, u8 nLen)
{    
    /*********************************/
    // txBuf 发送方的buf，以下的写入全是写入txBuf
    // txBufLen 
    // 定义在成员变量中
    /*********************************/
    
    
    /*********************************/
    // 0 发送前清除发送队列
	rFlushSCS(); 
   /*********************************/
    
    
    
    /*********************************/
    // 1 构造发送数据帧 
    
    
    // 当前参数包的长度 
    // syncReadRxPacketLen=4
	syncReadRxPacketLen = nLen;
    
    
   // 校验和 为什么加上IDN？？？
	u8 checkSum = (4+0xfe) + IDN + MemAddr + nLen + INST_SYNC_READ; 
    
	u8 i;
    //写入两字节帧头标识
	writeSCS(0xff);
	writeSCS(0xff);
    
    //sync read 固定oxfe
	writeSCS(0xfe);
    
    // 写入数据长度
    // IDN 级联舵机的数目
    // 4 = id占用1B+instruct 占用1B + 数据起始地址memaddress占用1B+要读取的字节数目占用1B
	writeSCS(IDN+4);
    
    // 写入指令 
    // #define INST_SYNC_READ 0x82
	writeSCS(INST_SYNC_READ);
	
    // 写入要读取的数据起始地址
    writeSCS(MemAddr);
	// 写入从改起始地址连续读取的字节数
    writeSCS(nLen);
    
    // 写入级联舵机的数目
    // 这里为2
	for(i=0; i<IDN; i++){
		writeSCS(ID[i]);
		checkSum += ID[i];
	}
    
    //计算校验和并写入
	checkSum = ~checkSum;
	writeSCS(checkSum);
 /*********************************/
    
    
 /*如果发送方读取的是多个舵机的位置信息 速度信息，
 最终构造的发送数据帧txtBuf
 
 00 01 02 03 04 05 06 07 08 09
 FF FF FE 06 82 38 04 01 02 3A
 **/
    
    
 /*********************************/
    //2 通过一个串口对两个舵机1,2 发送数据
	wFlushSCS();
 /*********************************/
    
 /*********************************/
    //3 超时等待两个舵机返回信息
    //  在这里，串口已经接收舵机传回的信息,并存放在rx buf
	syncReadRxBuffLen = readSCS(syncReadRxBuff, syncReadRxBuffMax, syncTimeOut);
	return syncReadRxBuffLen;
/*********************************/
}

```

```c++

// 	unsigned char txBuf[255]; 发送buf的大小
//	int txBufLen; 发送buf的偏移量
int SCSerial::writeSCS(unsigned char bDat)
{
	txBuf[txBufLen++] = bDat;
	return txBufLen;
}
```

```c++
/* Write N bytes of BUF to FD.  Return the number written, or -1.

   This function is a cancellation point and therefore not marked with
   __THROW.  */
extern ssize_t write (int __fd, const void *__buf, size_t __n) __wur
    __attr_access ((__read_only__, 2, 3));


void SCSerial::wFlushSCS()
{
	if(txBufLen){
        // 往fd编号串口写入txtBuf
        // 底层会调用linux内核，不再展开
		txBufLen = write(fd, txBuf, txBufLen);
		txBufLen = 0;
	}
}
```

```c++
//这是没有超时的readCSC的重载，增加了串口超时等待字段
//nDat  syncReadRxBuff 接收buf，在这之前已经已经被设置
//nLen  syncReadRxBuffMax  buf的大小 在这之前已经被设置
int SCSerial::readSCS(unsigned char *nDat, int nLen, unsigned long TimeOut)
{	
    int fs_sel;
    fd_set fs_read;// 串口的位示图


        /**
     * fd_set = 一个装 16 个 long 的数组，共 16 × 64 = 1024 个 bit
    ┌────────────┬────────────┬─────┬────────────┐
    │ fds_bits[0]│ fds_bits[1]│ ... │fds_bits[15]│
    │  64 bit    │  64 bit    │     │  64 bit    │
    └────────────┴────────────┴─────┴────────────┘
    bit 0~63      bit 64~127           bit 960~1023

    index0       index1                index15
        0~63         64~127                960~1023
        fd0          fd64                  fd960
        fd1          fd65                  fd961
        fd2          fd66                  fd962
        ...          ...                   ...
        fd63         fd127                 fd1023
    */
	int rvLen = 0;// 已经读取到的字节数
    struct timeval time;
    FD_ZERO(&fs_read); // 位示图清零
    FD_SET(fd,&fs_read);// 将目前的串口文件描述符fd对应的位示图置1，表示我们要监控这个串口是否有数据可读
    time.tv_sec = 0;
    time.tv_usec = TimeOut*1000; //超时等待5000ms
    //使用select实现串口的多路通信
	while(1){
         // select (串口范围，读位示图，写位示图，异常位示图，超时)
        // 返回可以读的串口数量，如果返回值大于0，说明有数据可读，1代表有一个串口可读，2代表有两个串口可读；
        // 如果返回值等于0，说明超时，没有数据可读；
        // 如果返回值小于0，说明出错。
		fs_sel = select(fd+1, &fs_read, NULL, NULL, &time);
		if(fs_sel){
            // fd 是串口的文件描述符，read函数会从串口中按字节为单位读取数据
            // read 一次只读取一个字节
            // nDat是要写的缓冲区
            // rvlen 是nDat已经读取到多少个字节 用来往后写入新的字节
            // nlen是需要读取数据总字节的size
            // nlen-rvlen 代表还剩多少字节需要读取
            // nDat 就是 syncReadRxBuff 如果读取成功，这块buff里面一定会有数据
			rvLen += read(fd, nDat+rvLen, nLen-rvLen);
			//printf("nLen = %d rvLen = %d\n", nLen, rvLen);
			if(rvLen<nLen){
				continue;
			}else{
				return rvLen;
			}
		}else{
			//printf("serial read fd read return 0\n");
			return rvLen;
		}
	}
}

int SCSerial::readSCS(unsigned char *nDat, int nLen)
{	
    int fs_sel;
    /**
     * fd_set = 一个装 16 个 long 的数组，共 16 × 64 = 1024 个 bit
    ┌────────────┬────────────┬─────┬────────────┐
    │ fds_bits[0]│ fds_bits[1]│ ... │fds_bits[15]│
    │  64 bit    │  64 bit    │     │  64 bit    │
    └────────────┴────────────┴─────┴────────────┘
    bit 0~63      bit 64~127           bit 960~1023

    index0       index1                index15
        0~63         64~127                960~1023
        fd0          fd64                  fd960
        fd1          fd65                  fd961
        fd2          fd66                  fd962
        ...          ...                   ...
        fd63         fd127                 fd1023
    */
    fd_set fs_read; // 串口的位示图
	int rvLen = 0;  // 已经读取到的字节数
    struct timeval time;
    /**
     * 把 fs_read 指向的那个 fd_set 里的 16 个 long 全部写成 0，
     * 也就是 1024 个 bit 全清
     */
    FD_ZERO(&fs_read);
    /**
     * 把 fs_read 指向的那个 fd_set 里的第 fd 个 bit 置 1，
     * 也就是把串口的位示图里对应的 bit 置 1
     */
    FD_SET(fd,&fs_read);

    time.tv_sec = 0;
    time.tv_usec = IOTimeOut*1000;

    //使用select实现串口的多路通信
	while(1){


        //select + read 是如何进行串口多路通信的？




        // select (串口范围，读位示图，写位示图，异常位示图，超时)
        // select能根据串口范围和具体的位示图，判断哪些串口有数据可读，哪些串口可以写入数据，哪些串口有异常情况发生。

        // 返回可以读的串口数量，如果返回值大于0，说明有数据可读，1代表有一个串口可读，2代表有两个串口可读；
        // 如果返回值等于0，说明超时，没有数据可读；
        // 如果返回值小于0，说明出错。
		fs_sel = select(fd+1, &fs_read, NULL, NULL, &time);
		
        
        
        if(fs_sel){

            // fd 是串口的文件描述符，read函数会从串口中读取数据，
            // 并将读取到的数据存储到nDat缓冲区中，最多读取nLen字节。
            // rvLen 是已经读取到的字节数，nLen-rvLen 是还需要读取的字节数。
            // nDat+rvLen 是指向缓冲区中下一个可写入的位置的指针。
			rvLen += read(fd, nDat+rvLen, nLen-rvLen);
			//printf("nLen = %d rvLen = %d\n", nLen, rvLen);
			if(rvLen<nLen){
				continue;
			}else{
				return rvLen;
			}
		}else{
			//printf("serial read fd read return 0\n");
			return rvLen;
		}
	}
}
```

通过select进行多路选择，read函数最终读取的两个级联舵机返回的数据帧。舵机通过串口返回的数据帧是按照低字节--->高字节发送的。这里DL=FD DH=0F ，但在计算机中我们是按照DHDL来进行表示数据的。

![](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261129191752239.png)

##### 3 多路数据帧的接收

```c++
int SCS::syncReadPacketRx(u8 ID, u8 *nDat)
{
    //用来读取ReadRxBuff的偏移量
	u16 syncReadRxBuffIndex = 0;
    //参数列表字节的大小 2字节的位置 2字节的速度 这里4字节
	syncReadRxPacket = nDat;
    //用来读取参数参数列表的偏移量
	syncReadRxPacketIndex = 0;
    // 错误码
	u8Error = 0;


	// 当前synceadRxBuff是否有足够的长度来存放下一个完整的数据帧
	// 当前syncReadRxBuff 结合当前偏移量能否满足存储数据帧1的空间
	// 当前syncReadRxBuff 结合当前偏移量能否满足存储数据帧2的空间
	// ..

	
    
 //当前的index+指令中其他长度6字节+读取的参数列表4字节 ，用来判断从当前index开始是否还能存下完整的一个数据帧
    while((syncReadRxBuffIndex+6+syncReadRxPacketLen)<=syncReadRxBuffLen){
		u8 bBuf[] = {0, 0, 0}; // 使用三个字节来从头判断是不是一个符合条件的数据帧
		u8 calSum = 0; // 当前读取数据帧的校验和

		//通过当前偏移量逐个字节读取
		while(syncReadRxBuffIndex<syncReadRxBuffLen){

			bBuf[0] = bBuf[1]; // 前前一个数据帧
			bBuf[1] = bBuf[2];// 前一个数据帧

			/**
			 * 
			 * syncReadRxBuff 里面存储了串口的数据帧，在RX里面，只需要进行解析即可
			 * 
			 * 数据帧的格式 FF FF 01 06 00 EA 03 00 00 0B
			 *            FF FF 02 06 00 00 00 00 00 F7
			 */

			bBuf[2] = syncReadRxBuff[syncReadRxBuffIndex++];//当前数据帧
			if(bBuf[0]==0xff && bBuf[1]==0xff && bBuf[2]!=0xff){
				// 只有满足上面的条件才开始读取
				break;
			}
		}
		if(bBuf[2]!=ID){
			// 当前数据帧中的ID字段和串口中的ID不一致，说明这不是想要解析的数据
			// 直接返回
			continue;
		}
		// 当前字节存储的是数据长度 
		// 当前字节所代表的长度 与 之前程序中的不同 ，说明这不是想要解析的数据
		// 直接返回
		if(syncReadRxBuff[syncReadRxBuffIndex++]!=(syncReadRxPacketLen+2)){
			continue;
		}

		// 工作状态 ，使用sync read 指令时，始终在第5个字节 [4]
		u8Status = syncReadRxBuff[syncReadRxBuffIndex++];

		// 数据帧中的 ID + (有效数据长度+2) + 工作状态
		calSum = ID + (syncReadRxPacketLen+2) + u8Status;
		for(u8 i=0; i<syncReadRxPacketLen; i++){
			
			// 解码位置position和speed参数
			syncReadRxPacket[i] = syncReadRxBuff[syncReadRxBuffIndex++];
			
			// 继续相加校验和需要的参数字段 position 2字节 speed 2 字节
			calSum += syncReadRxPacket[i];
		}

		// 计算最终的校验和
		calSum = ~calSum;

		// 如果校验和和发送方不一致，设置crc校验错误，丢弃该数据帧，并返回
		if(calSum!=syncReadRxBuff[syncReadRxBuffIndex++]){
			u8Error = ERR_CRC_CMP;
			return 0;
		}

		// 如果解析成功，会返回解析的参数字节长度
		// 在这里position 2字节 speed 2字节 返回4
		return syncReadRxPacketLen;
	}
	return 0;
}

```

```c++
for(u8 i=0; i<sizeof(ID); i++){
			//接收ID[i]同步读返回包
			if(!sms_sts.syncReadPacketRx(
				ID[i], rxPacket)){
				std::cout<<"ID:"<<(int)ID[i]<<" sync read error!"<<std::endl;
				continue;//接收解码失败
			}
			Position = sms_sts.syncReadRxPacketToWrod(15);//解码两个字节 bit15为方向位,参数=0表示无方向位
			
			//syncReadRxPacketIndex 是连续偏移的 ，所以 很容易找到speed
			Speed = sms_sts.syncReadRxPacketToWrod(15);//解码两个字节 bit15为方向位,参数=0表示无方向位
			std::cout<<"ID:"<<int(ID[i])<<" Position:"<<Position<<" Speed:"<<Speed<<std::endl;
		}
		usleep(10*1000);
	}
```

```c++
int SCS::syncReadRxPacketToWrod(u8 negBit)
{

	// 当前要取得字节的索引应该 < 参数的长度
	if((syncReadRxPacketIndex+1)>=syncReadRxPacketLen){
		u8Error = ERR_BUFF_LEN;
		return -1;
	}


	// 串口发送的数据是 低位--->高位，需要进行转换  
	// EA 03 是串口发过来的
	// EA是低位 03是高位 ----> 需要转换为 03 EA
	// 
	int Word = SCS2Host(syncReadRxPacket[syncReadRxPacketIndex], syncReadRxPacket[syncReadRxPacketIndex+1]);
	
	
	syncReadRxPacketIndex += 2;//用来解析下一个参数的索引
	if(negBit){
		if(Word&(1<<negBit)){
			Word = -(Word & ~(1<<negBit));
		}
	}
	return Word;
}
```







串口发送的数据是低字节到高字节，计算机需要按照小端方式进行解析，由高字节->低字节。

![image-20261129194104003](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261129194104003.png)

使用同样的步骤解码2字节参数，两者的操作是基本相同的

```c++
			Speed = sms_sts.syncReadRxPacketToWrod(15);//解码两个字节 
```





在串口读取的结束阶段

```c++
//释放掉分配在堆上的read buf
sms_sts.syncReadEnd();

//关闭对应的串口
sms_sts.end();


/* Close the file descriptor FD.

 This function is a cancellation point and therefore not marked with
   __THROW.  */
   
// 串口是如何关闭的这里不在详细的展开源代码，会调用内核函数
extern int close (int __fd);



void SCSerial::end()
{
	//将串口无效化
	fd = -1;
	//调用上面的串口进行关闭
	close(fd);
}

void SCS::syncReadEnd()
{	
	//	如果read buf的指针还指向堆区分配的读取buf
	//  进行相应的释放操作，并将读buf指针置为空
	if(syncReadRxBuff){
		delete syncReadRxBuff;
		syncReadRxBuff = NULL;
	}
}
```

