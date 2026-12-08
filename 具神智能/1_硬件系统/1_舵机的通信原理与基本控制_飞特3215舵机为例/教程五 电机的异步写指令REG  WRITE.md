

##### 教程5 电机的异步写指令REG  WRITE

###### 前言

```c++
经过教程1-4，你应该很熟悉电机的基本控制了。对于定时任务的电机，我们希望先将其指令写进内存缓冲区内，在每一个电机收到action指令后，再同步执行，级联电机的同步延迟大大降低。

REG WRITE指令与SYNC WRITE \WRITE指令的使用方式是类似的，不论是发送的指令数据帧，还是接收ACK返回电机的执行状态（如果用户设置了电机的运行状态字段，会返回对应的status）。
```

###### 异步写之前的准备

![image-20261208213243600](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261208213243600.png)

![image-20261206212759376](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261206212759376.png)

![image-20261208205140929](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261208205140929.png)

![image-20261206195453523](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261206195453523.png)

###### 1 REG WRITE异步写指令的整体流程

```c++
#include <iostream>
#include "SCServo.h"

//定义时钟总线
SMS_STS sms_sts;

int main(int argc, char **argv)
{
	if(argc<2){
        std::cout<<"argc error!"<<std::endl;
        return 0;
	}
	std::cout<<"serial:"<<argv[1]<<std::endl;
    
    //设置对应通信波特率
    if(!sms_sts.begin(1000000, argv[1])){
        std::cout<<"Failed to init sms/sts motor!"<<std::endl;
        return 0;
    }
	while(1){
		//舵机(ID1/ID2)以最高速度V=60*0.732=43.92rpm，加速度A=50*8.7deg/s^2，运行至P1=4095位置
        
        //使用REG WRITE指令将用户命令写入缓冲区暂存
		sms_sts.RegWritePosEx(1, 4095, 60, 50);
		sms_sts.RegWritePosEx(2, 4095, 60, 50);
		
        //向电机发送ACTION指令，执行缓冲区暂存的用户指令
        sms_sts.RegWriteAction();
		std::cout<<"pos = "<<4095<<std::endl;
		usleep(((4095-0)*1000/(60*50)+(60*50)*10/(50)+50)*1000);//[(P1-P0)/(V*50)]*1000+[(V*50)/(A*100)]*1000 + 50(误差)
  
        //使用REG WRITE指令将用户命令写入缓冲区暂存
		//舵机(ID1/ID2)以最高速度V=60*0.732=43.92rpm，加速度A=50*8.7deg/s^2，运行至P0=0位置
		sms_sts.RegWritePosEx(1, 0, 60, 50);
		sms_sts.RegWritePosEx(2, 0, 60, 50);
        
        //向电机发送ACTION指令，执行缓冲区暂存的用户指令
		sms_sts.RegWriteAction();
		std::cout<<"pos = "<<0<<std::endl;
		usleep(((4095-0)*1000/(60*50)+(60*50)*10/(50)+50)*1000);//[(P1-P0)/(V*50)]*1000+[(V*50)/(A*100)]*1000 + 50(误差)
	}
	sms_sts.end();
	return 1;
}


```

###### 2 缓存电机指令参数buf

```c++
int SMS_STS::RegWritePosEx(u8 ID, s16 Position, u16 Speed, u8 ACC)
{
	if(Position<0){
		Position = -Position;
		Position |= (1<<15);
	}

	//用来存储 电机指令参数
	// acc 1B pos 2B  runtime 2B speed 2B
	u8 bBuf[7];
	bBuf[0] = ACC;
	// 将目标位置拆分为两个字节写入到buf中
	Host2SCS(bBuf+1, bBuf+2, Position);
	// 将运行时间拆分为两个字节写入到buf中
	Host2SCS(bBuf+3, bBuf+4, 0);
	// 将运行速度拆分为两个字节写入到buf中
	Host2SCS(bBuf+5, bBuf+6, Speed);
	
    
    //以上面为例执行完后
    // bBuf[7]缓存的内容如下
    //32 ff0f 0000    3c00
    //acc pos runtime speed
    
    
	// 执行异步写指令，将电机指令暂存缓冲区
	return regWrite(ID, SMS_STS_ACC, bBuf, 7);
}

```

```
电机1的指令参数列表如下:    
32 ff0f 0000    3c00
acc pos runtime speed
```

​	![image-20261208210244936](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261208210244936.png)

###### 3 组成对应的指令数据帧

```c++
//异步写指令
//舵机ID，MemAddr内存表地址，写入数据，写入长度
int SCS::regWrite(u8 ID, u8 MemAddr, u8 *nDat, u8 nLen)
{
	//清除总线上的输入队列	
	rFlushSCS();
	//按照指令格式组成真正发送的数据包
	writeBuf(ID, MemAddr, nDat, nLen, INST_REG_WRITE);
	//调用内核函数将指令数据帧写入到对应的串口设备fd对应的电机中
	//对于异步写指令，每一个级联电机收到指令数据帧后会缓存在内存缓冲区
	//只有受到action指令后才会统一执行
	wFlushSCS();
	//用户等待电机应答
	//并不是所有指令都存在应答数据包
	return Ack(ID);
}
```

```c++
void SCS::writeBuf(u8 ID, u8 MemAddr, u8 *nDat, u8 nLen, u8 Fun)
{
	u8 msgLen = 2; //ping指令长度为2，其他指令长度为参数长+2
	u8 bBuf[6];
	u8 CheckSum = 0;
	bBuf[0] = 0xff;   // 2帧头
	bBuf[1] = 0xff;  
	bBuf[2] = ID;   // 舵机ID
	bBuf[4] = Fun; //  指令类型
	if(nDat){
		msgLen += nLen + 1;
		bBuf[3] = msgLen;
		bBuf[5] = MemAddr; // 不论是读指令还是写指令 读写的起始地址总是固定在下标为5的这一个字节
		writeSCS(bBuf, 6);
		
	}else{ // ping 指令会走这个逻辑
		bBuf[3] = msgLen;
		writeSCS(bBuf, 5);
	}
	CheckSum = ID + msgLen + Fun + MemAddr;
	u8 i = 0;
	//nDat 存储的是参数，其他的不存储
	if(nDat){
		for(i=0; i<nLen; i++){
			CheckSum += nDat[i];
		}
		writeSCS(nDat, nLen);
	}
	writeSCS(~CheckSum);
}
```

```c++
void SCSerial::wFlushSCS()
{
	if(txBufLen){
		txBufLen = write(fd, txBuf, txBufLen);
		txBufLen = 0;
	}
}
```

```
电机1的REG WRITE发送的指令数据帧最终如下：
bBuf[6]的指令头
bBuf[7]的参数列表
发送buf txBuf[14]=bBuf[6]+bBuf[7]+1Bchecksum
```

![image-20261208212650248](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261208212650248.png)

![image-20261208210244936](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261208210244936.png)

![image-20261208211125688](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261208211125688.png)

######  4 REG WRITE 指令会给ID舵机返回一个4字节的应答包

```c++
int	SCS::Ack(u8 ID)
{
	u8Error = 0;
    // 0xfe代表254 最多级联254的舵机
    // Level代表在对舵机进行写指令时，是否给用户写入指令成功与否的反馈
    // Level 1 需要设置 工作状态u8Status 
	// 返回的数据帧中 bBuf[2] 存储了对应的工作状态 
    // u8Status=bBuf[2]
    // u8Status=0x00 舵机工作状态正常
    // u8Status 0000 0000
    // 对应的故障位为1
    // bit0:1 电压异常
    // bit1 1 磁编码异常
    // bit2:1 温度异常
    // bit3:1 电流异常
    // bit5:1 负载过载
    if(ID!=0xfe && Level){
        // checkHead
        // 第0层屏障 找到0xff 0xff 
        // 如果不满足数据帧的定义直接返回
        // 从舵机返回的数据中找到0xff 0xff
        // 会过滤掉前面的垃圾数据帧
        // 过滤能力有限
		if(!checkHead()){
			u8Error = ERR_NO_REPLY;
			return 0;
		}
		u8Status = 0;
        // 非sync write指令返回四个字节
        // id 有效数据长度 工作状态 checksum
		u8 bBuf[4];
        
        // 第一层屏障 如果返回的不是4个字节
        // 设置错误码 返回0
		if(readSCS(bBuf, 4)!=4){
			u8Error = ERR_NO_REPLY;
			return 0;
		}
        
        //第二层屏障 
        //如果你发送指令中的舵机ID与接收的ID不一致
        // 返回对应的错误码
		if(bBuf[0]!=ID){
			u8Error = ERR_SLAVE_ID;
			return 0;
		}
        
        // 第三层屏障
        // 如果返回的数据帧的有效长度不是2字节
		if(bBuf[1]!=2){
			u8Error = ERR_BUFF_LEN;
			return 0;
		}
        
        // 这个返回的数据帧是有效的
        // 计算检验和
		u8 calSum = ~(bBuf[0]+bBuf[1]+bBuf[2]);
		
        // 如果通过返回数据计算的校验和和提供的不匹配
        // 舵机发送的数据是错误的
        // 没有纠错能力
        // 不能判断哪些bit再传输中出现错误，也不能进行对应的bit纠错
        if(calSum!=bBuf[3]){
			u8Error = ERR_CRC_CMP;
			return 0;
		}
        // 到这里返回才拿到正确的数据帧
        // 工作状态0x00
        // u8 u8Status;//舵机状态 定义在SCS总线类中
		u8Status = bBuf[2];
	}
    //返回1代表成功
	return 1;
}
```

```
执行完REG WRITE指令后 ,电机 ID1 ID2分别收到的ACK应答包如下:
```

![image-20261208211838131](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261208211838131.png)

![image-20261208212227848](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261208212227848.png)

```c++
/*checkHead 是事后对齐，不是事前保证。
它能吃掉少量脏字节，但吃不准“脏字节里恰好含 FF”的情况。 

缓冲里是 00 12 34 FF FF 01 02 00 FB（3 个垃圾 + 正常帧）
*/
int SCS::checkHead()
{
	u8 bDat;
	u8 bBuf[] = {0, 0};
	u8 Cnt = 0;
	while(1){

		// 如果读取一个字节超时，直接返回-1，代表检查失败
		if(!readSCS(&bDat, 1)){
			return 0;
		}
		bBuf[1] = bBuf[0];
		bBuf[0] = bDat;

		// 如果连续读到两个 0xFF，就认为找到了帧头，返回 1
		if(bBuf[0]==0xff && bBuf[1]==0xff){
			break;
		}
		Cnt++;


/*
Cnt 每跳过一个无效字节加 1，超过 10 就 return 0。算下来：
能容忍FF FF前面有多少个垃圾 不超过10个，如果超过10个 直接丢弃此帧，返回0

垃圾 ≤ 9 个：能救回来
垃圾 ≥ 10 个：读到第 11 个字节还没凑出 FF FF，直接放弃，返回 0
这个阈值是为了快速失败——线上全是噪声时，没必要一直读到超时，
早点返回让上层重试 */

/**垃圾末尾正好是 0xFF 时会误判
垃圾 00 11 FF + 真帧头 FF FF */

		if(Cnt>10){
			return 0;
		}
	}
	return 1;
}

```

```c++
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

###### 5 执行Action指令

![image-20261208213405150](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261208213405150.png)

```c++
//执行ACTION指令
//所有电机同步执行在缓冲区中预缓存的电机指令
//舵机ID
//发送指令与前面的发送方式类似，下面的函数不再展开
//执行完ACTION指令后不会收到来自电机的反馈

int SCS::RegWriteAction(u8 ID)
{
    //清除总线上的发送队列
	rFlushSCS();
    
    //组成ACTION指令数据帧
    // FF FF FE 02 05 FA 固定格式
	writeBuf(ID, 0, NULL, 0, INST_REG_ACTION);
    // 将指令发送电机
    // 电机在收到ACTION指令后会
    // 执行缓存区预缓存的电机指令
	wFlushSCS();
    
    // 电机在收到ACTION指令后不会返回状态给用户
	return Ack(ID);
}
```

###### 6 退出TTL总线

```c++
/* Close the file descriptor FD.

   This function is a cancellation point and therefore not marked with
   __THROW.  */
extern int close (int __fd);

void SCSerial::end()
{
    //将对应的串口编号从位示图中清除
	fd = -1;
    //关闭串口通信
	close(fd);
}
```

