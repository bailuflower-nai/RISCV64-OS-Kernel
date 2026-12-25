#include "kernel.h"

#define reg(offset) (*(volatile uint8_t*)(UART_BASE+offset))
#define BUF_SIZE 512
#define MAX_LOOP_PER_ISR 10

struct buf{
    volatile uint64_t head;
    volatile uint64_t tail;
    volatile uint8_t buf[BUF_SIZE];
};

static struct buf rx_buf;
static struct buf tx_buf;

volatile uint64_t rx_overflow=0;

static int if_full(struct buf *x){
    return x->head-x->tail==BUF_SIZE;
}

static int if_empty(struct buf *x){
    return x->head==x->tail;
}

static void push(struct buf *x,uint8_t c){
    x->buf[x->head & (BUF_SIZE-1)]=c;
    x->head++;
}

static uint8_t pop(struct buf *x){
    uint8_t ch=x->buf[x->tail & (BUF_SIZE-1)];
    x->tail++;
    return ch;
}

void uart_init(){
    reg(UART_IER)=0;

    reg(UART_LCR)=LCR_DLAB;
    reg(UART_DLL)=(uint8_t)(UART_DIVISOR & 0xff);
    reg(UART_DLM)=(uint8_t)((UART_DIVISOR >> 8) & 0xff);

    reg(UART_LCR)=LCR_8N1;

    reg(UART_FCR)= FCR_FIFO_EN | FCR_RXCLR | FCR_TXCLR;

    reg(UART_MCR)=0;

    reg(UART_IER)|=IER_RX;

    tx_buf.head=0;
    tx_buf.tail=0;
    rx_buf.head=0;
    rx_buf.tail=0;
}

int uart_putc(uint8_t c){
    while(if_full(&tx_buf)){
        uint64_t old_sie;
        __asm__ volatile("csrrci %0, sstatus, 2":"=r"(old_sie)::"memory");
        if((reg(UART_LSR) & LSR_THRE) && !if_empty(&tx_buf)){
            reg(UART_THR)=pop(&tx_buf);
        }
        __asm__ volatile("csrw sstatus, %0"::"r"(old_sie):"memory");
    }
    push(&tx_buf,c);
    reg(UART_IER)=(IER_RX | IER_TX);//意味着只要有数据，中断使能一定是开着的
    return 0;
}

long uart_getc(void){
    if(if_empty(&rx_buf)){
        return -1;
    }
    return pop(&rx_buf);
}

void uart_flush(void){
    uint64_t old_sie=intr_save();
    reg(UART_IER)&=~IER_TX; //关中断，这边自己发         
    while(!if_empty(&tx_buf)){
        while(!(reg(UART_LSR) & LSR_THRE));
        reg(UART_THR)=pop(&tx_buf);    
    }
    while(!(reg(UART_LSR) & LSR_TEMT)); 
    intr_restore(old_sie);
}

void putchar(char ch){
    uart_putc(ch);
}

long getchar(void){
    return uart_getc();
}

static void uart_rx_isr(void){
    int counter=0;
    while((reg(UART_LSR) & LSR_DR) && counter<100){
        uint8_t c=reg(UART_RBR);
        if(!if_full(&rx_buf)){
            push(&rx_buf,c);
        }
        else rx_overflow++;
        counter++;
    }
}

static void uart_tx_isr(void){
    while(!if_empty(&tx_buf) && (reg(UART_LSR) & LSR_THRE)){
        uint8_t c=pop(&tx_buf);
        if(if_empty(&tx_buf))reg(UART_IER)&=~IER_TX;
        reg(UART_THR)=c;
    }
    if(if_empty(&tx_buf)){
        reg(UART_IER)&=~IER_TX;
    }
}

void uart_isr(void){
    uint8_t iir;
    for(int i=0;i<MAX_LOOP_PER_ISR;i++){
        iir=reg(UART_IIR);
        if(iir & 0x01)return;
        switch(iir & 0x0f){
            case IIR_RX:
            case IIR_RXTO:{
                uart_rx_isr();
                break;
            }
            case IIR_TX:{
                uart_tx_isr();
                break;
            }
            case IIR_LSR:{
                reg(UART_LSR);
                break;
            }
            default:break;
        }
   }
}
