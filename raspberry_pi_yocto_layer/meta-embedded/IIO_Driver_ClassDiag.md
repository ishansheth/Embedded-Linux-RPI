```mermaid

classDiagram
direction TB

class i2c_driver {
    +probe()
    +remove()
}

class i2c_client {
    +device dev
    +i2c_adapter adapter
    +i2c_device_id name
}

class iio_dev {
    +device dev
    +const iio_info info
    +iio_chan_spec channels
    +num_channels
    +modes
    +iio_trigger trig
    +iio_buffer buffer
}

class adxl345_data {
    +i2c_client* client
    +iio_trigger* trig
    +mutex lock
}

class iio_info {
    +read_raw()
    +write_raw()
    +write_raw_get_fmt()
}

class iio_chan_spec {
    +type
    +modified
    +channel
    +info_mask_separate
    +scan_index
    +scan_type
}

class iio_trigger {
    +device dev
    +set_trigger_state()
    +validate_device()
}

class iio_poll_func {
    +indio_dev
    +h()
    +thread()
}

class iio_buffer {
    +access
    +scan_mask
    +length
    +bytes_per_datum
}

class kfifo {
    +buffer storage
    +size
    +read()
    +write()
}

class adxl345_irq_handler {
    +irq_handler()
}

class adxl345_trigger_handler {
    +trigger_handler()
}

class adxl345_set_trigger_state {
    +set_trigger_state()
}

i2c_driver --> i2c_client : probe receives
i2c_client --> iio_dev : parent device
iio_dev *-- adxl345_data : private allocation
iio_dev --> iio_info : info pointer
iio_dev --> iio_chan_spec : channels array
iio_dev --> iio_trigger : selected trigger
iio_dev --> iio_buffer : attached buffer
iio_trigger --> iio_poll_func : schedules polling
iio_poll_func --> adxl345_trigger_handler : invokes
iio_buffer --> kfifo : storage backend
adxl345_data --> i2c_client : hardware access
adxl345_data --> iio_trigger : owns trigger reference
adxl345_irq_handler --> iio_trigger : polls trigger
adxl345_set_trigger_state ..|> iio_trigger : callback implementation
adxl345_trigger_handler ..> iio_buffer : pushes samples
adxl345_trigger_handler ..> adxl345_data : reads sensor

```
