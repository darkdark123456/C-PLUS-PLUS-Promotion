##### 教程四 舵机的同步写SyncWrite指令

###### **阅读前准备** 理解电机的同步指令码格式及舵机参数的内存编址

```
理解电机的同步指令码格式及舵机参数的内存编址，这一部分在前面的舵机教程中已经详细讲过，这里不再赘述，给出SyncWrite对应的指令编码和内存编址表，供以参考.
```

![image-20261130165049335](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261130165049335.png)![image-20261130170820445](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261130170820445.png)

###### 0 电机同步写的整体流程

```c++
电机的同步写指令 SyncWrite 与 普通的Write单个电机的指令写的操作步骤类似，两者有一个明显的不同点就是SyncWrite指令不会收到舵机的status。除此之外，两者基本没有什么差别，会write指令就会syncwrite指令的操作，通过一个操作应该能学会一系列的操作。
```

```c++
#include <iostream>
#include "SCServo.h"
//1 创建总线对象
SMS_STS sms_sts;
//2 配置要写的电机数目，目标参数等
//note: 在工业系统的实际落地开发中最好有一个上位机配置软件，或者json配置文件，这样使用起来不管是安全性还是效率都会大大的提高
u8 ID[2];         //级联的电机数目
s16 Position[2]; //两字节的目标位置参数
u16 Speed[2];   //2字节的速度参数
u8 ACC[2];     //2字节的加速度参数

int main(int argc, char **argv)
{
	if(argc<2){
        std::cout<<"argc error!"<<std::endl;
        return 0;
	}
    //3 设置电机的通信波特率
	std::cout<<"serial:"<<argv[1]<<std::endl;
    if(!sms_sts.begin(1000000, argv[1])){
        std::cout<<"Failed to init sms/sts motor!"<<std::endl;
        return 0;
    }
    //4 配置具体的参数 见上述的note
	ID[0] = 1;//舵机ID1
	ID[1] = 2;//舵机ID2
	// Speed[0] = 60;//最高速度V=60*0.732=43.92rpm
	// Speed[1] = 60;//最高速度V=60*0.732=43.92rpm
	
	Speed[0] = 60;//最高速度V=60*0.732=43.92rpm
	Speed[1] = 60;//最高速度V=60*0.732=43.92rpm
	
	ACC[0] = 50;//加速度A=50*8.7deg/s^2
	ACC[1] = 50;//加速度A=50*8.7deg/s^2
	while(1){
		//舵机(ID1/ID2)以最高速度V=60*0.732=43.92rpm，加速度A=50*8.7deg/s^2，运行至P1=4095位置
		Position[0] = 4095;
		Position[1] = 4095;
		//5 向ID序列中的电机写入对应的参数
		sms_sts.SyncWritePosEx(ID, 2, Position, Speed, ACC);
		std::cout<<"pos = "<<4095<<std::endl;
		
         //6通过时延的计算公式进行指令等待
        //note 原程序中的时延设置还是有点问题，在这个时延下 电机转不到4095步数就会重新回中位，并再次执行指令
		// 这个时延的计算方式我认为是存在问题的
		usleep(((4095-0)*1000/(60*50)+(60*50)*10/(50)+50)*1000);;//[(P1-P0)/(V*50)]*1000+[(V*50)/(A*100)]*1000 + 50(误差)
		//usleep(((4095-0)*1000/(128*50)+(128*50)*10/(64)+50)*1000);
        
         //6 控制舵机回到中位
		//舵机(ID1/ID2)以最高速度V=60*0.732=43.92rpm，加速度A=50*8.7deg/s^2，运行至P0=0位置
		Position[0] = 0;
		Position[1] = 0;
		//回到初始值为0的位置，回到中位
		sms_sts.SyncWritePosEx(ID, 2, Position, Speed, ACC);
		std::cout<<"pos = "<<0<<std::endl;
        
        // 通过时延计算公式执行下一次指令
		usleep(((4095-0)*1000/(60*50)+(60*50)*10/(50)+50)*1000);//[(P1-P0)/(V*50)]*1000+[(V*50)/(A*100)]*1000 + 50(误差)
		//usleep(((4095-0)*1000/(128*50)+(128*50)*10/(64)+50)*1000);
	}
    // 释放总线上释放的堆区buf
    // 将串口fd从位示图中删除
	sms_sts.end();
	return 1;
}


```

###### 1 将设置的参数写入到offBuf中

![image-20261130203559711](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261130203559711.png)

```c++
void SMS_STS::SyncWritePosEx(u8 ID[], u8 IDN, s16 Position[], u16 Speed[], u8 ACC[])
{
	// 用来存放参数列表 acc pos runtme speed
	// 如果级联电机数目为2
	// offbuf size=7*2
	// 同理如果级联的电机数目增加也可以进行相应的计算
	// 其中0-6 为电机1的参数列表
	// 7-13为电机2的参数列表
    u8 offbuf[7*IDN];
	
	// 循环为每一个电机写入参数
	for(u8 i = 0; i<IDN; i++){
		// 是否需要反写
		// 如果需要反写需要考虑符号位
		if(Position[i]<0){
			Position[i] = -Position[i];
			Position[i] |= (1<<15);
		}

		// 获得当前设置的电机速度
		u16 V;
		if(Speed){
			V = Speed[i];
		}else{
			V = 0;
		}
		//获得当前电机设置的加速度
		if(ACC){

			// 将其写入到对应的位置的buf中
			// 需要考虑偏移
			// 0-6 7-13
			// 因为每一个电机的指令是原子性的，所以参数是连续地址分布
			offbuf[i*7] = ACC[i];
		}else{
			offbuf[i*7] = 0;
		}

		// 写入目标位置参数
		// 如果是电机1 写入到下标1-2
		// 如果是电机2 写入到下标8-9
        Host2SCS(offbuf+i*7+1, offbuf+i*7+2, Position[i]);
        
		
		// 写入运行时间参数 电机中没有设置 将连续的2字节置0
		// 如果是电机1 3-4 写入0x00 0x00
		// 如果是电机2 10-11 写入0x00 0x00
		Host2SCS(offbuf+i*7+3, offbuf+i*7+4, 0);

		// 写入运行速度参数 
		// 如果是电机1 5-6 连续写入两字节
		// 如果是电机2 12-13 连续写入两字节
        Host2SCS(offbuf+i*7+5, offbuf+i*7+6, V);
    }
```

```c++
//1个16位数拆分为2个8位数
//DataL为低位，DataH为高位
void SCS::Host2SCS(u8 *DataL, u8* DataH, u16 Data)
{
	if(End){ //大端存储 按照人类习惯的方式
		*DataL = (Data>>8);
		*DataH = (Data&0xff);
	}else{ //计算机使用的小端存储 
		// 例如 data 4095
		// 人习惯的大端存储 0x0fff 由高字节--->低字节
		            //00 01
		// 计算机习惯的 ff 0f 由低字节---->高字节
		*DataH = (Data>>8);
		*DataL = (Data&0xff);
	}
}
```

```
向两个级联电机中的SyncWrite指令从0x29位置连续写入7字节后，

参数列表如下所示。note：0x29 acc 1B 0x2a pos 2B 0x2c runtime 2B 0x2e speed 2B
```

![image-20261201203337874](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261201203337874.png)

###### 2 通过参数列表填充完整的SyncWrite指令

```
syncWrite(ID, IDN, SMS_STS_ACC, offbuf, 7);
```

![image-20261130203535824](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261130203535824.png)



![image-20261130203510648](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261130203510648.png)



![image-20261130203612897](C:\Users\mzc228699\AppData\Roaming\Typora\typora-user-images\image-20261130203612897.png)