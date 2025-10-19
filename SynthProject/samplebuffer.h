#pragma once
#ifndef SAMPLEBUFFER_H
#define SAMPLEBUFFER_H

#include <stddef.h>
//#include <qspi.h>
#include <cstdint>

/** Sample buffer with record and playback.
 * Modded by this Github rep on March and April 2025

By: Alex Virgona
*/
template <size_t kBufferSize>
class SampleBuffer
{
  public:
    SampleBuffer() {}
    ~SampleBuffer() {}

    void Init()
    {
        Clear();
        recording_ = false;
        write_ptr_ = 0;
        playing_   = false;
        empty_     = true;
        read_ptr_  = 0;
        start_ptr_ = 0; // added
        stop_ptr_  = kBufferSize; // added
        initial_start_ptr_ = 0; // added
        initial_stop_ptr_ = kBufferSize; // added
        loop_count_ = 0; // added
        inf_looping_ = false; //added
        time_res_ = static_cast<int>(5.0 / 100.0 * kBufferSize); // added - 5% of the size of the buffer
    }

    void Clear()
    {
        for(size_t i = 0; i < kBufferSize; i++)
        {
            buffer_[i] = 0.f;
        }
        start_ptr_ = 0; // added
        stop_ptr_   = kBufferSize; // added
        empty_=true; // added
    }

    void Record(bool start = true)
    {
        if(start)
        {
            Clear();
        }
        recording_ = start;
        write_ptr_ = 0;
    }

    void Play(bool start = true)
    {
        playing_  = start;
        read_ptr_ = start_ptr_; // modified - Start playback from the trimmed start
        loop_count_ = 0; // added
        inf_looping_ = false; // added
    }

    void AddLoops(size_t added_loops=1){
        loop_count_ +=added_loops;
        inf_looping_ = false; // added
    }

    void ResetLoops(){
        loop_count_ = 0;
        inf_looping_ = false; // added
    }

    void AdVitamAeternamLoops(){
        inf_looping_=true;
    }

    float Process(const float sample)
    {
        Write(sample);
        return Read();
    }

    void Write(const float sample)
    {
        if(recording_)
        {
            empty_=false; // added
            buffer_[write_ptr_] = sample;
            
            stop_ptr_=write_ptr_; // added
            initial_stop_ptr_ = write_ptr_; // added
            time_res_ = static_cast<int>(5.0 / 100.0 * (initial_stop_ptr_-initial_start_ptr_)); // added
            write_ptr_++;
            if(write_ptr_ >= kBufferSize)
            {
                recording_ = false;
                stop_ptr_=kBufferSize; // added
                initial_stop_ptr_ = kBufferSize; // added
                write_ptr_ = 0;
            }
        }
    }

    void WriteAmount(uint32_t address, uint32_t size, uint8_t* sd_buffer){
        //buffer_[write_ptr_] = sample;
        
        // 256-byte aligned, normalized address value
        uint32_t adjusted_addr = (address) & (uint32_t)(~0xff);
        
        std::copy(&sd_buffer[adjusted_addr],
            &sd_buffer[adjusted_addr + size],
            &buffer_[start_ptr_]);
    
        stop_ptr_=write_ptr_+size;
        initial_stop_ptr_ = write_ptr_+size;
        time_res_ = static_cast<int>(5.0 / 100.0 * (initial_stop_ptr_-initial_start_ptr_));
        write_ptr_+=size;
        if(write_ptr_ >= kBufferSize)
        {
            stop_ptr_=kBufferSize;
            initial_stop_ptr_ = kBufferSize;
            write_ptr_ = 0;
        }
    }

    float Read()
    {
        if(playing_)
        {
            if(read_ptr_ <= start_ptr_){ // added
                //playing_  = false; // added
                read_ptr_ = start_ptr_; // added
                //return 0.f; // added
            }

            if (read_ptr_ >= stop_ptr_){
                if (loop_count_ >= 1 || inf_looping_){ // added
                    read_ptr_ = start_ptr_; // added
                    if (loop_count_>=1){loop_count_--;}  // added
                }
                else{ // added
                    playing_  = false; // added
                    read_ptr_ = start_ptr_; // added
                    return 0.f; // added
                }
            }
            float out = buffer_[read_ptr_];
            read_ptr_++;
            return out;
        }
        else
        {
            return 0.f;
        }
    }

    void SetStart(size_t start) { start_ptr_ = start; } // added
    void SetStop(size_t stop) { stop_ptr_ = stop; } // added

    bool Trim(int start_change=0, int stop_change=0, int start_amount=0, int stop_amount=0) // 0 = nothing , 1 = substract, 2 = add
    {
        if (start_amount == 0) start_amount = time_res_;
        if (stop_amount == 0) stop_amount = time_res_;

        // substract start
        if (start_change==1 && stop_change==0 && static_cast<int>(start_ptr_)-static_cast<int>(start_amount)>=0){
            start_ptr_ = start_ptr_ - start_amount;
            return 1;
        }
        //add start
        else if (start_change==2 && stop_change==0 && static_cast<int>(start_ptr_)+static_cast<int>(start_amount) <= static_cast<int>(stop_ptr_) && static_cast<int>(start_ptr_)+static_cast<int>(start_amount) <= static_cast<int>(initial_stop_ptr_)){
            start_ptr_ = start_ptr_ + start_amount;
            return 1;
        }
        // substract stop
        else if (start_change==0 && stop_change==1 && static_cast<int>(stop_ptr_)-static_cast<int>(stop_amount) >= static_cast<int>(start_ptr_) && static_cast<int>(stop_ptr_)-static_cast<int>(stop_amount)>=0){
            stop_ptr_ = stop_ptr_ - stop_amount;
            return 1;
        }
        // add stop
        else if (start_change==0 && stop_change==2 && static_cast<int>(stop_ptr_)+static_cast<int>(stop_amount) <= static_cast<int>(initial_stop_ptr_)){
            stop_ptr_ = stop_ptr_ + stop_amount ;
            return 1;
        }
        return 0;
    }

    size_t GetValues(int k){
        if (k==0){
            return (int)start_ptr_;
        }
        else if (k==1){
            return (int)stop_ptr_;
        }
        else if (k==2){
            return (int)time_res_;
        }
        else if (k==3){
            return (int)start_ptr_-(int)time_res_;
        }
        else if (k==4){
            return (int)stop_ptr_-(int)time_res_;
        }
        else {
            return 0;
        }
    }

    void ResetStartStop(){ // added
        start_ptr_=initial_start_ptr_;
        stop_ptr_ = initial_stop_ptr_;
    }

    bool IsPlaying() const { return playing_; }
    bool IsRecording() const { return recording_; }
    bool IsEmpty() const { return empty_; }

  private:
    size_t write_ptr_;
    size_t read_ptr_;
    size_t start_ptr_; // added
    size_t stop_ptr_;   // added
    size_t initial_start_ptr_; // added
    size_t initial_stop_ptr_; // added
    size_t loop_count_; // added
    bool inf_looping_; // added
    int time_res_; // added
    bool   playing_;
    bool   recording_;
    bool empty_;
    float  buffer_[kBufferSize];
};

#endif // SAMPLEBUFFER_H
