

##### 前置知识

```
基本单位 rpm 与 rps  ，含义 每分钟转多少转 每秒转多少转

简单的换算关系表 这里不再详细进行推导
换算     系数
1rpm     1/60转/s
1rmp     6°/s
1rpm     0.1047rad/s

速度单位 0.732rmp/步 --->对应角度 0.732*6=4.4°/s代表转速。最高转速对应60，约为60*0.732=44rpm --->44*6=264°/s
4096步<===>360° 用264°/的速度走完一圈需要大概1.37s，加上开头的加速时间，末尾的减速时间，总共约为2s







```



##### **1 控制舵机移动的整体流程**

```
舵机的写指令相比于舵机的读指令和同步读指令要简单的多，但是需要一点舵机的基本常识，例如舵机的速度 加速度 扭矩 空载扭矩 最大扭矩 舵机每走一步对应的弧度是多少...
```

###### 查找对应的指令格式

发送的数据帧格式与接收数据帧格式

##### ![image-20261129203913884](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261129203913884.png)![image-20261129203924340](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261129203924340.png)

###### 查找需要写参数的内存地址表

```
这里以加速度 目标位置 运行速度为例;

// 注意指令优化
保证指令原子性的执行能够加快指令的执行速度，所以，即使在这里运行时间字段没有用到，也要填充0，不要拆分为两条指令进行执行。即先发送一条指令 0x29 0x2A的加速度和目标位置，再发送一条指令0x2e控制舵机的速度。两条指令之间存在延迟。
```

![image-20261130143942329](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261130143942329.png)

##### 2 如何向舵机的寄存器中写入指令

###### 整体流程

```c++
写指令之前与sync read及其他指令一样，都需要根据指令组成指令数据帧.这在教程二已经详细的解析过，这里不再进行过多的赘述。
```

```c++
#include <iostream>
#include "SCServo.h"

//定义总线
SMS_STS sms_sts;

int main(int argc, char **argv)
{
	if(argc<2){
        std::cout<<"argc error!"<<std::endl;
        return 0;
	}
    
	std::cout<<"serial:"<<argv[1]<<std::endl;
    // 设置舵机串口对应的波特率
    if(!sms_sts.begin(1000000, argv[1])){
        std::cout<<"Failed to init sms/sts motor!"<<std::endl;
        return 0;
        
    }
    
    // 循环写入
	while(1){
		// 舵机(ID1)以最高速度V=60*0.732=43.92rpm，加速度A=50*8.7deg/s^2，运行至P1=4095位置
        
		sms_sts.WritePosEx(1, 4095, 2400, 50);
		std::cout<<"pos = "<<4095<<std::endl;
		usleep(((4095-0)*1000/(60*50)+(60*50)*10/(50)+50)*1000);//[(P1-P0)/(V*50)]*1000+[(V*50)/(A*100)]*1000 + 50(误差)
  
		// 舵机(ID1)以最高速度V=60*0.732=43.92rpm，加速度A=50*8.7deg/s^2，运行至P0=0位置
		sms_sts.WritePosEx(1, 0, 2400, 50);
		std::cout<<"pos = "<<0<<std::endl;
		usleep(((4095-0)*1000/(60*50)+(60*50)*10/(50)+50)*1000);//[(P1-P0)/(V*50)]*1000+[(V*50)/(A*100)]*1000 + 50(误差)
	}
    
    // 清除再堆区申请的buf 
    // 并将fd置为-1 表示从位示图中删除此串口
	sms_sts.end();
    
	return 1;
}

```

###### 将待发送的参数放入Bbuf 缓冲区

```
加速度1B 目标位置2B 运行时间2B 运行速度2B
```

```c++
int SMS_STS::WritePosEx(u8 ID, s16 Position, u16 Speed, u8 ACC)
{
	if(Position<0){ // 是否需要符号位，进行反写
		Position = -Position;
		Position |= (1<<15);
	}
    //参数列表的形式
    首地址 0x29 [acc 1B][目标位置 2B] [运行时间 2B] [运行速度 2B]
    
    
    
    // 存储参数列表的数组
	u8 bBuf[7];
    
    // 第一个参数加速度
	bBuf[0] = ACC; //1
	// 连续写2字节的位置信息
    Host2SCS(bBuf+1, bBuf+2, Position); //2
	// 不需要运行时间字段 将其连续2字节置为0 什么也不做
    Host2SCS(bBuf+3, bBuf+4, 0); //2
    // 连续写2字节的速度
	Host2SCS(bBuf+5, bBuf+6, Speed);//2
	
    // 所有的参数列表中的字节已经准备就绪
    // 拼接数据头 指令 校验和等
    // 根据fd 串口编号 0x29地址调用内核函数write(...)进行写入
    // 计算ACK 
	return genWrite(ID, SMS_STS_ACC, bBuf, 7);
}
```

红色的部分为bBuf[7]写入的指令参数

![image-20261130105917896](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261130105917896.png)

```c++
// 注意！！！！
// 通过串口向舵机发送数据帧是 [低字节 高字节]的大端形式存储
// 通过舵机串口接收到数据帧进行解析是 [高字节 低字节]的小端形式存储
//1个16位数拆分为2个8位数
//DataL为低位，DataH为高位
void SCS::Host2SCS(u8 *DataL, u8* DataH, u16 Data)
{
	if(End){
		*DataL = (Data>>8);
		*DataH = (Data&0xff);
	}else{
		*DataH = (Data>>8);
		*DataL = (Data&0xff);
	}
}
```

###### 清零TTL总线上的输入缓冲区

###### 组成一个完整的发送数据帧txBuf

###### txBuf

```c++
//普通写指令
//舵机ID，MemAddr内存表地址，写入数据，写入长度
int SCS::genWrite(u8 ID, u8 MemAddr, u8 *nDat, u8 nLen)
{
    
    //刷线TTL总线上的输入缓冲区
	rFlushSCS();
    
    //使用写指令将已经组成的参数buf与数据头、指令头、校验和等组合成一个完整的发送数据帧
	writeBuf(ID, MemAddr, nDat, nLen, INST_WRITE);
	
    //调用内核函数中的write(...) 
    wFlushSCS();
    
    
    //使用read读取串口返回的数据并进行校验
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
int SCSerial::writeSCS(unsigned char *nDat, int nLen)
{

    //textbuf 存储的是oxff - 参数的首地址
    //textbuf 存储的是要发送的数据帧
	while(nLen--){
		txBuf[txBufLen++] = *nDat++;
	}
	return txBufLen; //将数据写入发送缓冲区，等待发送，这里包括校验和
}
```

txBuf

![image-20261130110000663](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261130110000663.png)

###### 调用内核函数write向舵机写入指令

```c++
/* Write N bytes of BUF to FD.  Return the number written, or -1.
   This function is a cancellation point and therefore not marked with
   __THROW.  */
extern ssize_t write (int __fd, const void *__buf, size_t __n) __wur
    __attr_access ((__read_only__, 2, 3));


void SCSerial::wFlushSCS()
{
	if(txBufLen){
        // fd 要写入的串口编号
        // txBuf 写入的指令数据帧
        // txBufLen 写入的指令数据帧的长度
		txBufLen = write(fd, txBuf, txBufLen);
		txBufLen = 0;
	}
}
```

##### 3 接收舵机的返回数据帧

```
普通的write指令不需要返回舵机的其他参数，只需要返回ACK数据帧，用工作状态字段来判断用户是否写入成功。如果该字段为0x00，则写入成功，否则写入失败。
```

![image-20261130151016957](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261130151016957.png)

###### 	接收write ACK应答整体流程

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

![image-20261130153302773](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261130153302773.png)

###### 从串口连接舵机所返回的数据帧中check帧头

```
从串口连接舵机所返回的数据帧中check 2字节帧头0xff 0xff
```



```c++
/*checkHead 是事后对齐，不是事前保证。
它能吃掉少量脏字节，但吃不准“脏字节里恰好含 FF”的情况。 

缓冲里是 00 12 34 FF FF 01 02 00 FB（3 个垃圾 + 正常帧）
*/
int SCS::checkHead()
{
    //每一次读取一个字节
	u8 bDat;
	
    //使用2字节的循环缓冲区
    // 如果连续碰到0xff 0xff 就认为得到了一个完整的数据帧头
    // 会解析这个0xff 0xff 开头的数据帧
    u8 bBuf[] = {0, 0};
    // 超时次数
    // 如果超过10次数读取失败 就直接返回0，代表什么也没获取到
	u8 Cnt = 0;
	while(1){

		// 如果读取一个字节超时，直接返回-1，代表检查失败
		if(!readSCS(&bDat, 1)){
			return 0;
		}
		
        // 循环赋值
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
		
        // 超过超时次数限制
        // 程序不会再读取此串口的返回的数据帧了
        // 直接返回0 代表此时舵机发送数据实际是失败的
		if(Cnt>10){
			return 0;
		}
	}
	return 1;
}
```

###### 使用Bbuf[4]读取4字节参数列表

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

![image-20261130153316136](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261130153316136.png)

##### 4 通信结束 关闭串口 从位示图中移除fd

```c++
// 通信结束
// 将当前串口从TTL总线中移除
sms_sts.end();

/* Close the file descriptor FD.
   This function is a cancellation point and therefore not marked with
   __THROW.  */
extern int close (int __fd);

void SCSerial::end()
{
    // 关闭对应的编号串口fd
    // 并将fd从位置图中删除
	fd = -1;
    // 会调用上面的内核函数close(...)
	close(fd);
}
```

